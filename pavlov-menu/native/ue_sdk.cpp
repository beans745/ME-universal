#include "ue_sdk.hpp"

#include <android/log.h>
#include <dlfcn.h>
#include <elf.h>
#include <link.h>
#include <sys/types.h>
#include <sys/uio.h>
#include <unistd.h>

#include <algorithm>
#include <atomic>
#include <cerrno>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#define PV_SDK_TAG "IIPavlovMenu"
#define PV_SDK_LOG(...) __android_log_print(ANDROID_LOG_INFO, PV_SDK_TAG, __VA_ARGS__)

namespace pvsdk {
namespace {

using u8 = uint8_t;
using u16 = uint16_t;
using u32 = uint32_t;
using u64 = uint64_t;
using i32 = int32_t;

// ---------------------------------------------------------------------------
// UE 5.1 shipping (arm64) offsets. These are validated against live memory
// before use; a mismatch leaves the runtime unresolved and every feature in a
// safe no-op state instead of dereferencing a guessed pointer.
// ---------------------------------------------------------------------------
constexpr size_t kObjSize = 0x28;
constexpr size_t kObjIndexOff = 0x0C;
constexpr size_t kObjClassOff = 0x10;
constexpr size_t kObjNameOff = 0x18;
constexpr size_t kObjOuterOff = 0x20;

constexpr size_t kUFieldNextOff = 0x28;

constexpr size_t kFieldClassOff = 0x08;
constexpr size_t kFieldNextOff = 0x20;
constexpr size_t kFieldNameOff = 0x28;
constexpr size_t kPropArrayDimOff = 0x38;
constexpr size_t kPropElementSizeOff = 0x3C;
constexpr size_t kPropFlagsOff = 0x40;
constexpr size_t kPropOffsetOff = 0x4C;
constexpr size_t kPropSize = 0x78;

constexpr u32 kChunkBits = 16;
constexpr u32 kChunkSize = 1u << kChunkBits;
constexpr size_t kItemStride = 0x18;
constexpr i32 kMaxChunksSanity = 4096;
constexpr i32 kMaxObjectsSanity = 64 * 1024 * 1024;
constexpr int kMaxNameBlocksSanity = 8192;

struct Range {
    uintptr_t lo = 0;
    uintptr_t hi = 0;  // exclusive
};

struct MapsInfo {
    std::vector<Range> readable;
    std::vector<Range> writable;
    bool loaded = false;
};

struct ModuleSegment {
    uintptr_t lo = 0;
    uintptr_t hi = 0;
    int flags = 0;
};

struct UStructLayout {
    bool valid = false;
    bool chain = false;
    size_t superOff = 0x30;
    size_t childrenOff = 0x38;
    size_t childPropsOff = 0x40;
    size_t propsSizeOff = 0x48;
};

struct ObjectsInfo {
    bool ok = false;
    uintptr_t globalAddr = 0;
    uintptr_t tableAddr = 0;
    uintptr_t preallocAddr = 0;
    i32 maxElements = 0;
    i32 numElements = 0;
    i32 maxChunks = 0;
    i32 numChunks = 0;
    i32 firstGc = 0;
    i32 lastNonGc = -1;
    i32 maxNonGc = 0;
    int candidates = 0;
    int validSamples = 0;
    std::vector<uintptr_t> chunks;
};

struct NamePoolInfo {
    bool ok = false;
    uintptr_t tableAddr = 0;
    uintptr_t block0 = 0;
    int usedBlocks = 0;
    int block0Entries = 0;
    int candidates = 0;
    int score = 0;
    std::string firstNames;
};

struct FieldInfo {
    uintptr_t addr = 0;
    uintptr_t owner = 0;
    std::string name;
    std::string className;
    i32 offset = 0;
    i32 arrayDim = 0;
    i32 elementSize = 0;
    u32 flagsLow = 0;
};

std::mutex g_mutex;
MapsInfo g_maps;
bool g_inited = false;
bool g_usePvm = false;
std::atomic<unsigned> g_ticks{0};

uintptr_t g_unrealBase = 0;
uintptr_t g_unrealEnd = 0;
size_t g_unrealSize = 0;
std::vector<ModuleSegment> g_unrealSegs;
std::vector<Range> g_unrealWritable;
std::vector<Range> g_unrealReadable;
size_t g_unrealWritableBytes = 0;

ObjectsInfo g_objects;
NamePoolInfo g_names;
UStructLayout g_layout;

// ---------------------------------------------------------------------------
// Memory range helpers
// ---------------------------------------------------------------------------
bool range_contains(const std::vector<Range>& ranges, uintptr_t addr, size_t len) {
    if (!addr || !len) return addr != 0 && len == 0;
    if (addr + len < addr) return false;
    size_t lo = 0, hi = ranges.size();
    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2;
        if (ranges[mid].lo <= addr) lo = mid + 1;
        else hi = mid;
    }
    if (!lo) return false;
    const Range& r = ranges[lo - 1];
    return addr >= r.lo && addr + len <= r.hi;
}

bool readable_fast(uintptr_t addr, size_t len) { return range_contains(g_maps.readable, addr, len); }

bool read_mem(uintptr_t addr, void* out, size_t len) {
    if (!out || !len) return false;
    if (!readable_fast(addr, len)) return false;
    std::memcpy(out, reinterpret_cast<const void*>(addr), len);
    return true;
}

bool safe_read(uintptr_t addr, void* out, size_t len) {
    if (!out || !len) return false;
    if (g_usePvm) {
        struct iovec li { out, len };
        struct iovec ri { reinterpret_cast<void*>(addr), len };
        const ssize_t n = process_vm_readv(getpid(), &li, 1, &ri, 1, 0);
        if (n == ssize_t(len)) return true;
        if (n >= 0 || errno == EFAULT) return false;
    }
    return read_mem(addr, out, len);
}

template <typename T>
bool read_val(uintptr_t addr, T& out, bool safe = false) {
    return safe ? safe_read(addr, &out, sizeof(T)) : read_mem(addr, &out, sizeof(T));
}

bool read_u16(uintptr_t a, u16& v, bool safe = false) { return read_val(a, v, safe); }
bool read_u32(uintptr_t a, u32& v, bool safe = false) { return read_val(a, v, safe); }
bool read_i32(uintptr_t a, i32& v, bool safe = false) { return read_val(a, v, safe); }
bool read_u64(uintptr_t a, u64& v, bool safe = false) { return read_val(a, v, safe); }
bool write_u32(uintptr_t a, u32 v) {
    if (!range_contains(g_maps.writable, a, sizeof(u32))) return false;
    std::memcpy(reinterpret_cast<void*>(a), &v, sizeof(u32));
    return true;
}
bool write_f32(uintptr_t a, float v) {
    u32 bits = 0;
    std::memcpy(&bits, &v, sizeof(bits));
    return write_u32(a, bits);
}

void probe_pvm() {
    int src = 0x5a17c0de;
    int dst = 0;
    struct iovec li { &dst, sizeof(dst) };
    struct iovec ri { &src, sizeof(src) };
    const ssize_t n = process_vm_readv(getpid(), &li, 1, &ri, 1, 0);
    g_usePvm = n == ssize_t(sizeof(dst)) && dst == src;
}

void merge_ranges(std::vector<Range>& v) {
    std::sort(v.begin(), v.end(), [](const Range& a, const Range& b) { return a.lo < b.lo; });
    std::vector<Range> out;
    for (const auto& r : v) {
        if (!out.empty() && r.lo <= out.back().hi) {
            if (r.hi > out.back().hi) out.back().hi = r.hi;
        } else {
            out.push_back(r);
        }
    }
    v.swap(out);
}

void refresh_maps_locked() {
    MapsInfo m;
    FILE* f = std::fopen("/proc/self/maps", "re");
    if (!f) {
        g_maps = m;
        return;
    }
    char line[1024];
    while (std::fgets(line, sizeof(line), f)) {
        unsigned long long start = 0, end = 0;
        char perms[8] = {};
        if (std::sscanf(line, "%llx-%llx %7s", &start, &end, perms) != 3) continue;
        if (end <= start) continue;
        Range r{uintptr_t(start), uintptr_t(end)};
        if (perms[0] == 'r') m.readable.push_back(r);
        if (perms[0] == 'r' && perms[1] == 'w') m.writable.push_back(r);
    }
    std::fclose(f);
    merge_ranges(m.readable);
    merge_ranges(m.writable);
    m.loaded = true;
    g_maps = std::move(m);

    g_unrealWritable.clear();
    g_unrealReadable.clear();
    g_unrealWritableBytes = 0;
    for (const auto& seg : g_unrealSegs) {
        for (const auto& r : g_maps.readable) {
            const uintptr_t lo = std::max(seg.lo, r.lo);
            const uintptr_t hi = std::min(seg.hi, r.hi);
            if (hi > lo) g_unrealReadable.push_back({lo, hi});
        }
        for (const auto& r : g_maps.writable) {
            const uintptr_t lo = std::max(seg.lo, r.lo);
            const uintptr_t hi = std::min(seg.hi, r.hi);
            if (hi > lo) g_unrealWritable.push_back({lo, hi});
        }
    }
    merge_ranges(g_unrealReadable);
    merge_ranges(g_unrealWritable);
    for (const auto& r : g_unrealWritable) g_unrealWritableBytes += size_t(r.hi - r.lo);
}

// ---------------------------------------------------------------------------
// Module discovery (libUnreal.so PT_LOAD ranges include the anonymous .bss)
// ---------------------------------------------------------------------------
struct PhdrCtx {
    bool found = false;
    uintptr_t base = 0;
    uintptr_t end = 0;
    std::vector<ModuleSegment> segs;
};

int phdr_cb(struct dl_phdr_info* info, size_t, void* data) {
    auto* ctx = static_cast<PhdrCtx*>(data);
    const char* name = info->dlpi_name ? info->dlpi_name : "";
    if (!std::strstr(name, "libUnreal.so")) return 0;
    ctx->found = true;
    ctx->base = uintptr_t(info->dlpi_addr);
    ctx->end = ctx->base;
    ctx->segs.clear();
    for (int i = 0; i < info->dlpi_phnum; ++i) {
        const auto& ph = info->dlpi_phdr[i];
        if (ph.p_type != PT_LOAD) continue;
        const uintptr_t lo = ctx->base + uintptr_t(ph.p_vaddr);
        const uintptr_t hi = lo + uintptr_t(ph.p_memsz);
        if (hi > ctx->end) ctx->end = hi;
        ctx->segs.push_back({lo, hi, int(ph.p_flags)});
    }
    return 1;
}

void find_unreal_locked() {
    PhdrCtx ctx;
    dl_iterate_phdr(phdr_cb, &ctx);
    if (!ctx.found) {
        g_unrealBase = g_unrealEnd = g_unrealSize = 0;
        g_unrealSegs.clear();
        return;
    }
    g_unrealBase = ctx.base;
    g_unrealEnd = ctx.end;
    g_unrealSize = size_t(ctx.end - ctx.base);
    g_unrealSegs = std::move(ctx.segs);
}

// ---------------------------------------------------------------------------
// FName pool discovery and decoding
// ---------------------------------------------------------------------------
size_t align2(size_t n) { return (n + 1) & ~size_t(1); }

bool plausible_ansi_char(u8 c) { return c >= 0x20 && c < 0x7f; }

bool decode_name_entry(uintptr_t entry, size_t avail, std::string& out, size_t& stride, bool safe) {
    u16 hdr = 0;
    if (avail < 2 || !read_u16(entry, hdr, safe)) return false;
    const bool wide = (hdr & 1u) != 0;
    const u32 len = (hdr >> 6) & 0x3FFu;
    if (!len || len > 768) return false;
    if (!wide) {
        stride = align2(2 + size_t(len) + 1);
        if (stride > avail) return false;
        out.resize(len);
        if (!safe_read(entry + 2, out.data(), len)) return false;
        u8 nul = 0xff;
        if (!read_val(entry + 2 + len, nul, safe) || nul != 0) return false;
        for (u8 c : out) {
            if (!plausible_ansi_char(c)) return false;
        }
    } else {
        stride = align2(2 + (size_t(len) + 1) * 2);
        if (stride > avail) return false;
        out.clear();
        out.reserve(len);
        for (u32 i = 0; i < len; ++i) {
            u16 ch = 0;
            if (!read_u16(entry + 2 + size_t(i) * 2, ch, safe)) return false;
            if (ch < 0x20 || ch >= 0x7f) return false;
            out.push_back(char(ch));
        }
        u16 nul = 0xffff;
        if (!read_u16(entry + 2 + size_t(len) * 2, nul, safe) || nul != 0) return false;
    }
    return true;
}

bool is_known_registry_name(const std::string& s) {
    return s == "Object" || s == "Package" || s == "Function" || s == "Name" || s == "Struct" ||
           s == "Class" || s == "Actor" || s == "World" || s == "Field" || s == "Property";
}

bool validate_name_block0(uintptr_t block, int& entriesOut, int& knownOut, std::string& sampleOut) {
    entriesOut = 0;
    knownOut = 0;
    sampleOut.clear();
    if (!block || (block & 7u) || !readable_fast(block, 8)) return false;
    // Index 0 of the global name pool is always "None".
    u16 hdr = 0;
    if (!read_u16(block, hdr)) return false;
    const bool wide = (hdr & 1u) != 0;
    const u32 len = (hdr >> 6) & 0x3FFu;
    if (wide || len != 4) return false;
    char none[5] = {};
    if (!read_mem(block + 2, none, 5) || std::memcmp(none, "None", 5) != 0) return false;
    size_t off = 8;
    while (off < 65536 && entriesOut < 96) {
        std::string name;
        size_t stride = 0;
        if (!decode_name_entry(block + off, 65536 - off, name, stride, false)) break;
        if (!stride) break;
        if (is_known_registry_name(name)) ++knownOut;
        if (entriesOut < 8) {
            if (!sampleOut.empty()) sampleOut += ",";
            sampleOut += name;
        }
        ++entriesOut;
        off += stride;
    }
    return entriesOut >= 24 && knownOut >= 2;
}

int count_valid_name_blocks(uintptr_t table, int cap) {
    int blocks = 0;
    int nullRun = 0;
    for (int k = 0; k < cap; ++k) {
        u64 p = 0;
        if (!read_u64(table + size_t(k) * 8, p, false)) break;
        if (!p) {
            if (++nullRun >= 48) break;
            continue;
        }
        nullRun = 0;
        if ((p & 7u) || !readable_fast(uintptr_t(p), 8)) break;
        u16 hdr = 0;
        if (!read_u16(uintptr_t(p), hdr)) break;
        const u32 len = (hdr >> 6) & 0x3FFu;
        if (!len || len > 768) break;
        ++blocks;
    }
    return blocks;
}

void discover_name_pool_locked() {
    NamePoolInfo best;
    best.candidates = 0;
    for (const auto& r : g_unrealWritable) {
        for (uintptr_t addr = (r.lo + 7u) & ~uintptr_t(7); addr + 8 <= r.hi; addr += 8) {
            u64 p = 0;
            std::memcpy(&p, reinterpret_cast<const void*>(addr), 8);
            if (!p) continue;
            const uintptr_t block0 = uintptr_t(p);
            if ((block0 & 7u) || !readable_fast(block0, 8)) continue;
            // Quick reject before decoding the entry chain.
            u16 hdr = 0;
            if (!read_u16(block0, hdr)) continue;
            if ((hdr & 1u) || ((hdr >> 6) & 0x3FFu) != 4) continue;
            char tag[5] = {};
            if (!read_mem(block0 + 2, tag, 5) || std::memcmp(tag, "None", 5) != 0) continue;
            ++best.candidates;
            int entries = 0, known = 0;
            std::string sample;
            if (!validate_name_block0(block0, entries, known, sample)) continue;
            const int used = count_valid_name_blocks(addr, 1024);
            const int score = entries * 4 + known * 40 + used * 200;
            if (!best.ok || score > best.score) {
                best.ok = true;
                best.tableAddr = addr;
                best.block0 = block0;
                best.usedBlocks = std::max(1, used);
                best.block0Entries = entries;
                best.score = score;
                best.firstNames = sample;
            }
        }
    }
    g_names = std::move(best);
}

bool decode_fname_id_locked(u32 id, std::string& out) {
    out.clear();
    if (!g_names.ok) return false;
    const u32 blockIdx = id >> 16;
    const u32 offset = id & 0xFFFFu;
    if (blockIdx >= u32(kMaxNameBlocksSanity)) return false;
    u64 blockPtr = 0;
    if (!read_u64(g_names.tableAddr + size_t(blockIdx) * 8, blockPtr, false) || !blockPtr) return false;
    const uintptr_t block = uintptr_t(blockPtr);
    if (!readable_fast(block, 2)) return false;
    if (offset < 2 || offset >= 65536) return false;
    size_t stride = 0;
    if (!decode_name_entry(block + offset, 65536 - offset, out, stride, false)) return false;
    return !out.empty();
}

bool decode_fname_value_locked(u32 comparison, u32 number, std::string& out) {
    if (!decode_fname_id_locked(comparison, out)) return false;
    // FName::Number is stored biased by one; 0 means "no suffix".
    if (number & 0xFFFFFF00u) return false;
    if (number != 0) {
        if (number > 1000000u) return false;
        out += "_";
        out += std::to_string(number - 1);
    }
    return true;
}

// ---------------------------------------------------------------------------
// GObjects discovery
// ---------------------------------------------------------------------------
uintptr_t object_from_table(const std::vector<uintptr_t>& chunks, i32 numChunks, i32 index) {
    if (index < 0 || numChunks <= 0) return 0;
    const i32 chunkIdx = index >> kChunkBits;
    if (chunkIdx < 0 || chunkIdx >= numChunks || chunkIdx >= i32(chunks.size())) return 0;
    const uintptr_t chunk = chunks[size_t(chunkIdx)];
    if (!chunk) return 0;
    u64 obj = 0;
    const uintptr_t item = chunk + size_t(index & i32(kChunkSize - 1)) * kItemStride;
    if (!read_u64(item, obj, false)) return 0;
    return uintptr_t(obj);
}

bool validate_object_at(uintptr_t obj, i32 expectedIndex) {
    if (!obj || (obj & 7u) || !readable_fast(obj, kObjSize)) return false;
    i32 idx = -1;
    u64 cls = 0;
    if (!read_i32(obj + kObjIndexOff, idx) || idx != expectedIndex) return false;
    if (!read_u64(obj + kObjClassOff, cls) || !cls) return false;
    const uintptr_t classPtr = uintptr_t(cls);
    if ((classPtr & 7u) || !readable_fast(classPtr, kObjSize)) return false;
    return true;
}

bool validate_gobjects_candidate(uintptr_t addr, const std::vector<Range>& wrange, ObjectsInfo& out) {
    (void) wrange;
    u32 maxEl = 0, numEl = 0, maxCh = 0, numCh = 0;
    u64 tablePtr = 0, prealloc = 0;
    if (!read_u64(addr + 0x10, tablePtr) || !read_u64(addr + 0x18, prealloc)) return false;
    if (!read_u32(addr + 0x20, maxEl) || !read_u32(addr + 0x24, numEl) || !read_u32(addr + 0x28, maxCh) ||
        !read_u32(addr + 0x2C, numCh))
        return false;
    if (!tablePtr || (tablePtr & 7u) || !readable_fast(uintptr_t(tablePtr), 8)) return false;
    if (prealloc && !readable_fast(uintptr_t(prealloc), 8)) return false;
    const i32 maxElements = i32(maxEl), numElements = i32(numEl), maxChunks = i32(maxCh), numChunks = i32(numCh);
    if (maxElements < int(kChunkSize) || maxElements > kMaxObjectsSanity) return false;
    if (numElements < 16 || numElements > maxElements) return false;
    if (maxChunks < 1 || maxChunks > kMaxChunksSanity) return false;
    if (numChunks < 1 || numChunks > maxChunks) return false;
    if (int64_t(numChunks - 1) * kChunkSize > int64_t(maxElements)) return false;
    if (int64_t(maxChunks) * kChunkSize < int64_t(maxElements)) return false;
    if (!readable_fast(uintptr_t(tablePtr), size_t(numChunks) * 8)) return false;

    i32 firstGc = 0, lastNonGc = 0, maxNonGc = 0;
    if (!read_i32(addr + 0x00, firstGc) || !read_i32(addr + 0x04, lastNonGc) || !read_i32(addr + 0x08, maxNonGc))
        return false;
    if (firstGc < 0 || firstGc > numElements) return false;
    if (lastNonGc < -1 || lastNonGc >= maxElements) return false;
    if (maxNonGc < 0 || maxNonGc > maxElements) return false;

    ObjectsInfo cand;
    cand.globalAddr = addr;
    cand.tableAddr = uintptr_t(tablePtr);
    cand.preallocAddr = uintptr_t(prealloc);
    cand.maxElements = maxElements;
    cand.numElements = numElements;
    cand.maxChunks = maxChunks;
    cand.numChunks = numChunks;
    cand.firstGc = firstGc;
    cand.lastNonGc = lastNonGc;
    cand.maxNonGc = maxNonGc;
    cand.chunks.resize(size_t(numChunks));
    for (i32 c = 0; c < numChunks; ++c) {
        u64 p = 0;
        if (!read_u64(cand.tableAddr + size_t(c) * 8, p) || !p) return false;
        const uintptr_t chunk = uintptr_t(p);
        const i32 items = std::min<i32>(i32(kChunkSize), numElements - c * i32(kChunkSize));
        if (items <= 0) return false;
        if ((chunk & 7u) || !readable_fast(chunk, size_t(items) * kItemStride)) return false;
        cand.chunks[size_t(c)] = chunk;
    }

    int valid = 0, invalid = 0;
    auto check_slot = [&](i32 index) {
        if (index < 0 || index >= numElements) return;
        const i32 ci = index >> kChunkBits;
        const uintptr_t chunk = cand.chunks[size_t(ci)];
        const uintptr_t item = chunk + size_t(index & i32(kChunkSize - 1)) * kItemStride;
        u64 obj = 0;
        if (!read_u64(item, obj)) {
            ++invalid;
            return;
        }
        if (!obj) return;
        if (!validate_object_at(uintptr_t(obj), index)) {
            ++invalid;
            return;
        }
        const uintptr_t objp = uintptr_t(obj);
        u64 cls = 0;
        i32 clsIdx = -1;
        if (!read_u64(objp + kObjClassOff, cls) || !cls ||
            !read_i32(uintptr_t(cls) + kObjIndexOff, clsIdx) || clsIdx < 0 || clsIdx >= numElements) {
            ++invalid;
            return;
        }
        const uintptr_t looked = object_from_table(cand.chunks, numChunks, clsIdx);
        if (looked != uintptr_t(cls)) {
            ++invalid;
            return;
        }
        ++valid;
    };
    const i32 firstChunkItems = std::min<i32>(16, std::min<i32>(i32(kChunkSize), numElements));
    for (i32 j = 0; j < firstChunkItems; ++j) check_slot(j);
    for (i32 j = std::max<i32>(0, numElements - 8); j < numElements; ++j) check_slot(j);
    if (numElements > 70) {
        check_slot(numElements / 2);
        check_slot(numElements / 2 + 1);
    }
    if (valid < 3 || invalid > 0) return false;
    if (numElements < 200) return false;
    cand.validSamples = valid;
    out = std::move(cand);
    return true;
}

void discover_gobjects_locked() {
    ObjectsInfo best;
    best.candidates = 0;
    for (const auto& r : g_unrealWritable) {
        for (uintptr_t addr = (r.lo + 7u) & ~uintptr_t(7); addr + 0x30 <= r.hi; addr += 8) {
            u32 fields[4];
            // addr..addr+0x30 was bounds-checked against the live writable map.
            std::memcpy(fields, reinterpret_cast<const void*>(addr + 0x20), sizeof(fields));
            const u32 maxEl = fields[0], numEl = fields[1], maxCh = fields[2], numCh = fields[3];
            if (maxEl < u32(kChunkSize) || maxEl > u32(kMaxObjectsSanity)) continue;
            if (numEl < 200 || numEl > maxEl) continue;
            if (maxCh < 1 || maxCh > u32(kMaxChunksSanity) || numCh < 1 || numCh > maxCh) continue;
            ObjectsInfo cand;
            if (!validate_gobjects_candidate(addr, g_unrealWritable, cand)) continue;
            ++best.candidates;
            const long long score = (long long) cand.validSamples * 10000 + cand.numElements;
            if (!best.ok || score > (long long) best.validSamples * 10000 + best.numElements) {
                const int count = best.candidates;
                best = std::move(cand);
                best.candidates = count;
            }
        }
    }
    g_objects = std::move(best);
}

// ---------------------------------------------------------------------------
// UObject helpers
// ---------------------------------------------------------------------------
void refresh_chunks_locked() {
    if (!g_objects.ok || !g_objects.globalAddr) return;
    i32 numEl = 0, numCh = 0;
    if (read_i32(g_objects.globalAddr + 0x24, numEl) && numEl > 0 && numEl <= g_objects.maxElements)
        g_objects.numElements = numEl;
    if (read_i32(g_objects.globalAddr + 0x2C, numCh) && numCh > 0 && numCh <= g_objects.maxChunks)
        g_objects.numChunks = numCh;
    if (i32(g_objects.chunks.size()) < g_objects.numChunks) {
        const size_t old = g_objects.chunks.size();
        g_objects.chunks.resize(size_t(g_objects.numChunks), 0);
        for (size_t c = old; c < g_objects.chunks.size(); ++c) {
            u64 p = 0;
            if (!read_u64(g_objects.tableAddr + c * 8, p) || !p || (p & 7u) || !readable_fast(uintptr_t(p), 8)) {
                g_objects.chunks.resize(c);
                g_objects.numChunks = i32(c);
                break;
            }
            g_objects.chunks[c] = uintptr_t(p);
        }
    }
}

template <typename Fn>
void for_each_object_locked(Fn&& fn) {
    if (!g_objects.ok) return;
    refresh_chunks_locked();
    const i32 num = g_objects.numElements;
    for (size_t c = 0; c < g_objects.chunks.size(); ++c) {
        const uintptr_t chunk = g_objects.chunks[c];
        const i32 count = std::min<i32>(i32(kChunkSize), num - i32(c) * i32(kChunkSize));
        if (count <= 0) break;
        for (i32 j = 0; j < count; ++j) {
            u64 obj = 0;
            if (!read_u64(chunk + size_t(j) * kItemStride, obj) || !obj) continue;
            const uintptr_t op = uintptr_t(obj);
            if ((op & 7u) || !readable_fast(op, kObjSize)) continue;
            i32 internal = -1;
            if (!read_i32(op + kObjIndexOff, internal) || internal != i32(c) * i32(kChunkSize) + j) continue;
            fn(op);
        }
    }
}

bool obj_valid_locked(uintptr_t obj) {
    if (!obj || (obj & 7u) || !readable_fast(obj, kObjSize)) return false;
    i32 idx = -1;
    u64 cls = 0;
    if (!read_i32(obj + kObjIndexOff, idx) || idx < 0) return false;
    if (!read_u64(obj + kObjClassOff, cls) || !cls || (cls & 7u) || !readable_fast(uintptr_t(cls), kObjSize))
        return false;
    if (g_objects.ok) {
        const uintptr_t looked = object_from_table(g_objects.chunks, g_objects.numChunks, idx);
        if (looked != obj) return false;
    }
    return true;
}

bool raw_fname_locked(uintptr_t addr, std::string& out) {
    u32 comp = 0, num = 0;
    if (!read_u32(addr, comp) || !read_u32(addr + 4, num)) return false;
    return decode_fname_value_locked(comp, num, out);
}

bool obj_name_locked(uintptr_t obj, std::string& out) { return raw_fname_locked(obj + kObjNameOff, out); }

uintptr_t obj_class_locked(uintptr_t obj) {
    u64 cls = 0;
    return read_u64(obj + kObjClassOff, cls) ? uintptr_t(cls) : 0;
}

bool obj_class_name_locked(uintptr_t obj, std::string& out) {
    const uintptr_t cls = obj_class_locked(obj);
    if (!cls || (cls & 7u) || !readable_fast(cls, kObjSize)) return false;
    return obj_name_locked(cls, out);
}

bool is_a_locked(uintptr_t obj, const char* className) {
    uintptr_t cls = obj_class_locked(obj);
    for (int depth = 0; depth < 64 && cls; ++depth) {
        if (!obj_valid_locked(cls)) return false;
        std::string name;
        if (!obj_name_locked(cls, name)) return false;
        if (name == className) return true;
        if (!g_layout.valid) return false;
        u64 super = 0;
        if (!read_u64(cls + g_layout.superOff, super) || !super) return false;
        cls = uintptr_t(super);
    }
    return false;
}

bool field_name_locked(uintptr_t field, std::string& out) { return raw_fname_locked(field + kFieldNameOff, out); }

bool field_class_name_locked(uintptr_t field, std::string& out) {
    u64 fc = 0;
    if (!read_u64(field + kFieldClassOff, fc) || !fc) return false;
    const uintptr_t fcPtr = uintptr_t(fc);
    if ((fcPtr & 7u) || !readable_fast(fcPtr, 8)) return false;
    u32 comp = 0, num = 0;
    if (!read_u32(fcPtr, comp) || !read_u32(fcPtr + 4, num)) return false;
    if (!decode_fname_value_locked(comp, num, out)) return false;
    return out.find("Property") != std::string::npos || out == "Field";
}

int validate_ffield_chain_count_locked(uintptr_t field, int limit) {
    int n = 0;
    while (field && n < limit) {
        if ((field & 7u) || !readable_fast(field, kFieldNameOff + 8)) return -1;
        std::string fn, cn;
        if (!field_name_locked(field, fn) || fn.empty() || fn.size() > 128) return -1;
        if (!field_class_name_locked(field, cn) || cn.empty()) return -1;
        u64 next = 0;
        if (!read_u64(field + kFieldNextOff, next)) return -1;
        if (next && ((uintptr_t(next) & 7u) || !readable_fast(uintptr_t(next), kFieldNameOff + 8))) return -1;
        field = uintptr_t(next);
        ++n;
    }
    return n;
}

uintptr_t find_uclass_locked(const char* name) {
    uintptr_t found = 0;
    if (!g_objects.ok || !g_names.ok) return 0;
    for_each_object_locked([&](uintptr_t obj) {
        if (found) return;
        std::string on, cn;
        if (!obj_name_locked(obj, on) || on != name) return;
        if (!obj_class_name_locked(obj, cn) || cn != "Class") return;
        found = obj;
    });
    return found;
}

void detect_layout_locked() {
    g_layout = UStructLayout{};
    if (!g_objects.ok || !g_names.ok) return;
    const uintptr_t actorCls = find_uclass_locked("Actor");
    if (!actorCls) {
        PV_SDK_LOG("layout: Actor UClass not found");
        return;
    }
    struct Variant { bool chain; size_t super, children, cp, ps; };
    const Variant variants[2] = {
        {false, 0x30, 0x38, 0x40, 0x48},
        {true, 0x40, 0x48, 0x50, 0x58},
    };
    int bestScore = -1000;
    Variant best = variants[0];
    int bestFields = 0;
    for (const auto& v : variants) {
        int score = 0;
        int fields = 0;
        u64 super = 0, child = 0, cp = 0;
        read_u64(actorCls + v.super, super);
        if (super && obj_valid_locked(uintptr_t(super))) {
            std::string sn;
            if (obj_name_locked(uintptr_t(super), sn) && sn == "Object") score += 4;
            else score += 1;
        } else {
            score -= 2;
        }
        read_u64(actorCls + v.children, child);
        if (!child) score += 0;
        else if (obj_valid_locked(uintptr_t(child))) score += 2;
        else score -= 5;
        read_u64(actorCls + v.cp, cp);
        if (cp) {
            fields = validate_ffield_chain_count_locked(uintptr_t(cp), 128);
            if (fields > 0) score += 5 + (fields > 3 ? 1 : 0);
            else score -= 6;
        } else {
            score -= 1;
        }
        i32 ps = 0;
        if (read_i32(actorCls + v.ps, ps) && ps >= 0x20 && ps <= 0x1000000) score += 2;
        else score -= 2;
        if (score > bestScore) {
            bestScore = score;
            best = v;
            bestFields = fields;
        }
    }
    if (bestScore < 4) {
        PV_SDK_LOG("layout: ambiguous UStruct variant (score=%d)", bestScore);
        return;
    }
    g_layout.valid = true;
    g_layout.chain = best.chain;
    g_layout.superOff = best.super;
    g_layout.childrenOff = best.children;
    g_layout.childPropsOff = best.cp;
    g_layout.propsSizeOff = best.ps;
    PV_SDK_LOG("layout: UStruct variant=%s fields=%d score=%d", best.chain ? "chain" : "plain", bestFields,
               bestScore);
}

bool find_property_locked(uintptr_t classObj, const char* propName, FieldInfo& out) {
    if (!g_layout.valid || !propName) return false;
    uintptr_t cls = classObj;
    for (int depth = 0; depth < 64 && cls; ++depth) {
        if (!obj_valid_locked(cls)) break;
        u64 child = 0;
        if (read_u64(cls + g_layout.childPropsOff, child)) {
            uintptr_t field = uintptr_t(child);
            int guard = 0;
            while (field && guard++ < 8192) {
                if ((field & 7u) || !readable_fast(field, kPropSize)) break;
                std::string fn;
                if (!field_name_locked(field, fn)) break;
                if (fn == propName) {
                    FieldInfo fi;
                    fi.addr = field;
                    fi.owner = cls;
                    fi.name = fn;
                    if (!field_class_name_locked(field, fi.className)) return false;
                    if (!read_i32(field + kPropOffsetOff, fi.offset) || fi.offset < 0 || fi.offset > 0x1000000)
                        return false;
                    if (!read_i32(field + kPropArrayDimOff, fi.arrayDim) || fi.arrayDim < 1 || fi.arrayDim > 64)
                        fi.arrayDim = 1;
                    if (!read_i32(field + kPropElementSizeOff, fi.elementSize) || fi.elementSize < 0 ||
                        fi.elementSize > 0x100000)
                        fi.elementSize = 0;
                    read_u32(field + kPropFlagsOff, fi.flagsLow);
                    out = std::move(fi);
                    return true;
                }
                u64 next = 0;
                if (!read_u64(field + kFieldNextOff, next)) break;
                field = uintptr_t(next);
            }
        }
        u64 super = 0;
        if (!read_u64(cls + g_layout.superOff, super) || !super) break;
        cls = uintptr_t(super);
    }
    return false;
}

[[maybe_unused]] bool find_function_locked(uintptr_t classObj, const char* funcName, uintptr_t& out) {
    if (!g_layout.valid || !funcName) return false;
    uintptr_t cls = classObj;
    for (int depth = 0; depth < 64 && cls; ++depth) {
        if (!obj_valid_locked(cls)) break;
        u64 child = 0;
        if (read_u64(cls + g_layout.childrenOff, child)) {
            uintptr_t field = uintptr_t(child);
            int guard = 0;
            while (field && guard++ < 8192) {
                if (!obj_valid_locked(field)) break;
                std::string fn;
                if (obj_name_locked(field, fn) && fn == funcName) {
                    out = field;
                    return true;
                }
                u64 next = 0;
                if (!read_u64(field + kUFieldNextOff, next)) break;
                field = uintptr_t(next);
            }
        }
        u64 super = 0;
        if (!read_u64(cls + g_layout.superOff, super) || !super) break;
        cls = uintptr_t(super);
    }
    return false;
}

bool read_object_property_locked(uintptr_t obj, const char* propName, uintptr_t& out) {
    if (!obj_valid_locked(obj)) return false;
    const uintptr_t cls = obj_class_locked(obj);
    FieldInfo fi;
    if (!find_property_locked(cls, propName, fi)) return false;
    if (fi.className.find("ObjectProperty") == std::string::npos &&
        fi.className.find("ClassProperty") == std::string::npos)
        return false;
    u64 val = 0;
    if (!read_u64(obj + fi.offset, val)) return false;
    out = uintptr_t(val);
    return out != 0;
}

bool get_float_field_locked(uintptr_t obj, const FieldInfo& fi, float& out) {
    if (fi.className != "FloatProperty" || fi.offset < 0) return false;
    return read_val(obj + fi.offset, out, false);
}

bool set_float_field_locked(uintptr_t obj, const FieldInfo& fi, float v) {
    if (fi.className != "FloatProperty" || fi.offset < 0) return false;
    if (!obj_valid_locked(obj)) return false;
    return write_f32(obj + fi.offset, v);
}

// ---------------------------------------------------------------------------
// Mod state and UE reflection bindings
// ---------------------------------------------------------------------------
struct ModState {
    std::string category;
    int type = 0;
    bool on = false;
    int cycle = 0;
    float value = 0.f;
    bool defInit = false;
    bool defOn = false;
    int defCycle = 0;
    float defValue = 0.f;
};

struct BoundFloat {
    const char* modName = nullptr;
    FieldInfo field;
    bool resolved = false;
    float baseline = 0.f;
    bool wasDriven = false;  // we previously forced a non-default value; restore once when released
    float last = 0.f;
};

std::unordered_map<std::string, ModState> g_modStates;
bool g_dirty = true;
bool g_dumpRequested = false;
uintptr_t g_localPc = 0;
uintptr_t g_localPawn = 0;
uintptr_t g_moveComp = 0;
uintptr_t g_camMgr = 0;
unsigned g_nextResolveTick = 0;
std::string g_localSummary = "local player not resolved";
std::string g_report;

BoundFloat g_bWalk, g_bCrouch, g_bJump, g_bGravity, g_bAirControl, g_bGroundFriction, g_bBraking, g_bFov;
constexpr int kMovementModTotal = 9;  // speed, crouch, jump, gravity, aircontrol, nofriction, ice, highjump, moonjump

const ModState* state_locked(const char* id) {
    auto it = g_modStates.find(id);
    return it == g_modStates.end() ? nullptr : &it->second;
}

float slider_mul_locked(const char* id, float defVal) {
    const ModState* s = state_locked(id);
    if (!s || !std::isfinite(s->value)) return 1.f;
    if (std::fabs(s->value - defVal) < 0.001f) return 1.f;
    return s->value;
}

bool toggle_locked(const char* id) {
    const ModState* s = state_locked(id);
    return s && s->on;
}

float gravity_mul_locked() {
    static const float kMults[7] = {0.10f, 0.25f, 0.50f, 0.75f, 1.00f, 1.50f, 2.00f};
    const ModState* s = state_locked("movement_gravity");
    if (!s) return 1.f;
    if (s->cycle < 0 || s->cycle >= 7) return 1.f;
    return kMults[s->cycle];
}

void clear_binding_locked(BoundFloat& b, const char* modName) {
    b = BoundFloat{};
    b.modName = modName;
}

void capture_binding_locked(BoundFloat& b, uintptr_t moveObj, const char* prop, const char* modName) {
    clear_binding_locked(b, modName);
    FieldInfo fi;
    if (!find_property_locked(obj_class_locked(moveObj), prop, fi)) return;
    if (fi.className != "FloatProperty") return;
    float cur = 0.f;
    if (!get_float_field_locked(moveObj, fi, cur) || !std::isfinite(cur)) return;
    b.field = fi;
    b.baseline = cur;
    b.resolved = true;
}

void clear_bindings_locked() {
    clear_binding_locked(g_bWalk, "movement_speed");
    clear_binding_locked(g_bCrouch, "movement_crouch");
    clear_binding_locked(g_bJump, "movement_jump");
    clear_binding_locked(g_bGravity, "movement_gravity");
    clear_binding_locked(g_bAirControl, "movement_aircontrol");
    clear_binding_locked(g_bGroundFriction, "movement_nofriction");
    clear_binding_locked(g_bBraking, "movement_nofriction");
    clear_binding_locked(g_bFov, "visuals_fov");
}

void clear_local_locked() {
    g_localPc = g_localPawn = g_moveComp = g_camMgr = 0;
    clear_bindings_locked();
    g_localSummary = "local player not resolved";
}

void capture_movement_bindings_locked() {
    clear_bindings_locked();
    if (!g_localPc || !g_localPawn || !g_moveComp) return;
    capture_binding_locked(g_bWalk, g_moveComp, "MaxWalkSpeed", "movement_speed");
    capture_binding_locked(g_bCrouch, g_moveComp, "MaxWalkSpeedCrouched", "movement_crouch");
    capture_binding_locked(g_bJump, g_moveComp, "JumpZVelocity", "movement_jump");
    capture_binding_locked(g_bGravity, g_moveComp, "GravityScale", "movement_gravity");
    capture_binding_locked(g_bAirControl, g_moveComp, "AirControl", "movement_aircontrol");
    capture_binding_locked(g_bGroundFriction, g_moveComp, "GroundFriction", "movement_nofriction");
    capture_binding_locked(g_bBraking, g_moveComp, "BrakingFrictionFactor", "movement_nofriction");
    std::string pcName, pawnName, moveName, moveCls;
    obj_name_locked(g_localPc, pcName);
    obj_name_locked(g_localPawn, pawnName);
    obj_name_locked(g_moveComp, moveName);
    obj_class_name_locked(g_moveComp, moveCls);
    char buf[256];
    std::snprintf(buf, sizeof(buf), "PC=%s Pawn=%s Move=%s(%s)", pcName.c_str(), pawnName.c_str(), moveName.c_str(),
                  moveCls.c_str());
    g_localSummary = buf;
    g_dirty = true;
    PV_SDK_LOG("local: %s", buf);
}

void resolve_local_locked() {
    clear_local_locked();
    if (!g_objects.ok || !g_layout.valid) return;

    uintptr_t bestPc = 0, bestPawn = 0;
    for_each_object_locked([&](uintptr_t obj) {
        if (bestPc) return;
        std::string cn;
        if (!obj_class_name_locked(obj, cn)) return;
        if (cn.find("PlayerController") == std::string::npos) return;
        if (!is_a_locked(obj, "PlayerController")) return;
        uintptr_t pawn = 0;
        const char* pawnProps[] = {"Pawn", "AcknowledgedPawn", "Character"};
        for (const char* p : pawnProps) {
            if (read_object_property_locked(obj, p, pawn)) break;
        }
        if (!pawn || !obj_valid_locked(pawn) || !is_a_locked(pawn, "Pawn")) return;
        bestPc = obj;
        bestPawn = pawn;
    });
    if (!bestPc || !bestPawn) return;

    uintptr_t moveComp = 0;
    const char* moveProps[] = {"CharacterMovement", "MovementComponent", "PawnMovementComponent"};
    for (const char* p : moveProps) {
        if (read_object_property_locked(bestPawn, p, moveComp)) break;
    }
    if (!moveComp) {
        // Fallback: find the movement component owned by the local pawn.
        for_each_object_locked([&](uintptr_t obj) {
            if (moveComp) return;
            u64 outer = 0;
            if (!read_u64(obj + kObjOuterOff, outer) || uintptr_t(outer) != bestPawn) return;
            std::string cn;
            if (!obj_class_name_locked(obj, cn)) return;
            if (cn.find("MovementComponent") == std::string::npos) return;
            if (!is_a_locked(obj, "PawnMovementComponent")) return;
            moveComp = obj;
        });
    }
    if (!moveComp || !obj_valid_locked(moveComp)) return;
    std::string mcls;
    if (!obj_class_name_locked(moveComp, mcls) || mcls.find("MovementComponent") == std::string::npos) return;

    g_localPc = bestPc;
    g_localPawn = bestPawn;
    g_moveComp = moveComp;
    // Camera manager is optional: used only for the Field of View slider.
    uintptr_t camMgr = 0;
    if (read_object_property_locked(bestPc, "PlayerCameraManager", camMgr) && obj_valid_locked(camMgr)) {
        FieldInfo fi;
        if (find_property_locked(obj_class_locked(camMgr), "DefaultFOV", fi) && fi.className == "FloatProperty") {
            float cur = 0.f;
            if (get_float_field_locked(camMgr, fi, cur) && std::isfinite(cur) && cur > 1.f && cur < 179.f) {
                g_camMgr = camMgr;
                g_bFov.field = fi;
                g_bFov.baseline = cur;
                g_bFov.resolved = true;
            }
        }
    }
    capture_movement_bindings_locked();
}

bool verify_local_locked() {
    if (!g_localPc || !g_localPawn || !g_moveComp) return false;
    if (!obj_valid_locked(g_localPc) || !obj_valid_locked(g_localPawn) || !obj_valid_locked(g_moveComp)) return false;
    // If the controller now points at a different pawn (respawn / level change),
    // force a re-resolve so bindings and baselines are captured fresh.
    uintptr_t curPawn = 0;
    for (const char* p : {"Pawn", "AcknowledgedPawn", "Character"}) {
        if (read_object_property_locked(g_localPc, p, curPawn)) break;
    }
    if (curPawn && curPawn != g_localPawn) return false;
    if (g_bFov.resolved && (!g_camMgr || !obj_valid_locked(g_camMgr))) return false;
    return true;
}

void write_bound_held_locked(uintptr_t targetObj, BoundFloat& b, bool driven, float desired) {
    if (!b.resolved || !targetObj) return;
    if (driven) {
        if (!std::isfinite(desired)) return;
        float cur = 0.f;
        if (get_float_field_locked(targetObj, b.field, cur) && std::fabs(cur - desired) < 0.0005f) {
            b.wasDriven = true;
            b.last = cur;
            return;
        }
        if (set_float_field_locked(targetObj, b.field, desired)) {
            b.wasDriven = true;
            b.last = desired;
        }
    } else if (b.wasDriven) {
        // Release: restore the captured baseline exactly once, then leave the
        // field to the game (sprint/stance logic may manage it dynamically).
        if (set_float_field_locked(targetObj, b.field, b.baseline)) b.last = b.baseline;
        b.wasDriven = false;
    }
}

bool any_driven_locked() {
    return g_bWalk.wasDriven || g_bCrouch.wasDriven || g_bJump.wasDriven || g_bGravity.wasDriven ||
           g_bAirControl.wasDriven || g_bGroundFriction.wasDriven || g_bBraking.wasDriven || g_bFov.wasDriven;
}

bool bound_mod_active_locked() {
    if (any_driven_locked()) return true;
    if (g_bWalk.resolved && slider_mul_locked("movement_speed", 1.0f) != 1.0f) return true;
    if (g_bCrouch.resolved && slider_mul_locked("movement_crouch", 1.0f) != 1.0f) return true;
    const bool highJump = toggle_locked("movement_highjump");
    const bool moonJump = toggle_locked("movement_moonjump");
    if (g_bJump.resolved &&
        (slider_mul_locked("movement_jump", 1.0f) != 1.0f || highJump || moonJump))
        return true;
    if (g_bGravity.resolved &&
        (gravity_mul_locked() != 1.0f || moonJump || toggle_locked("movement_lowgrav")))
        return true;
    if (g_bAirControl.resolved && toggle_locked("movement_aircontrol")) return true;
    const bool noFriction = toggle_locked("movement_nofriction");
    if (g_bGroundFriction.resolved && (noFriction || toggle_locked("movement_ice"))) return true;
    if (g_bBraking.resolved && noFriction) return true;
    if (g_bFov.resolved) {
        const ModState* fs = state_locked("visuals_fov");
        const float defFov = (fs && fs->defInit) ? fs->defValue : 90.f;
        const float fov = (fs && std::isfinite(fs->value)) ? std::clamp(fs->value, 1.f, 179.f) : defFov;
        if (std::fabs(fov - defFov) > 0.05f) return true;
    }
    return false;
}

int mapped_movement_count_locked() {
    int n = 0;
    if (g_bWalk.resolved) ++n;
    if (g_bCrouch.resolved) ++n;
    if (g_bJump.resolved) ++n;
    if (g_bGravity.resolved) ++n;
    if (g_bAirControl.resolved) ++n;
    if (g_bGroundFriction.resolved) ++n;
    if (g_bGroundFriction.resolved) ++n;  // ice shares GroundFriction
    if (g_bJump.resolved) ++n;            // high jump
    if (g_bJump.resolved && g_bGravity.resolved) ++n;  // moon jump
    if (n > kMovementModTotal) n = kMovementModTotal;
    return n;
}

void dump_actors_locked() {
    if (!g_objects.ok || !g_layout.valid) return;
    std::unordered_map<uintptr_t, bool> actorClassCache;
    int count = 0, logged = 0;
    for_each_object_locked([&](uintptr_t obj) {
        const uintptr_t cls = obj_class_locked(obj);
        auto it = actorClassCache.find(cls);
        bool isActor = false;
        if (it != actorClassCache.end()) {
            isActor = it->second;
        } else {
            isActor = is_a_locked(obj, "Actor");
            actorClassCache[cls] = isActor;
        }
        if (!isActor) return;
        ++count;
        if (logged < 16) {
            std::string on, cn;
            if (obj_name_locked(obj, on) && obj_class_name_locked(obj, cn)) {
                PV_SDK_LOG("actor[%d] %s (%s)", logged, on.c_str(), cn.c_str());
                ++logged;
            }
        }
    });
    PV_SDK_LOG("actor dump: %d Actor-derived objects (%d logged)", count, logged);
}

void apply_mods_locked() {
    g_dirty = false;
    if (!g_moveComp || !verify_local_locked()) return;
    const float speedMul = slider_mul_locked("movement_speed", 1.0f);
    const float crouchMul = slider_mul_locked("movement_crouch", 1.0f);
    const float jumpMul = slider_mul_locked("movement_jump", 1.0f);
    const float gravMul = gravity_mul_locked();
    const bool highJump = toggle_locked("movement_highjump");
    const bool moonJump = toggle_locked("movement_moonjump");
    const bool lowGrav = toggle_locked("movement_lowgrav");
    const bool airControl = toggle_locked("movement_aircontrol");
    const bool noFriction = toggle_locked("movement_nofriction");
    const bool ice = toggle_locked("movement_ice");

    const bool jumpDriven = jumpMul != 1.0f || highJump || moonJump;
    const bool gravDriven = gravMul != 1.0f || moonJump || lowGrav;
    const bool frictionDriven = noFriction || ice;

    if (g_bWalk.resolved)
        write_bound_held_locked(g_moveComp, g_bWalk, speedMul != 1.0f, g_bWalk.baseline * speedMul);
    if (g_bCrouch.resolved)
        write_bound_held_locked(g_moveComp, g_bCrouch, crouchMul != 1.0f, g_bCrouch.baseline * crouchMul);
    if (g_bJump.resolved)
        write_bound_held_locked(g_moveComp, g_bJump, jumpDriven,
                                g_bJump.baseline * jumpMul * (highJump ? 1.6f : 1.f) * (moonJump ? 1.5f : 1.f));
    if (g_bGravity.resolved) {
        float grav = gravMul;
        if (moonJump) grav *= 0.35f;
        if (lowGrav) grav *= 0.35f;
        write_bound_held_locked(g_moveComp, g_bGravity, gravDriven, g_bGravity.baseline * grav);
    }
    if (g_bAirControl.resolved) write_bound_held_locked(g_moveComp, g_bAirControl, airControl, 1.0f);
    if (g_bGroundFriction.resolved)
        write_bound_held_locked(g_moveComp, g_bGroundFriction, frictionDriven,
                                noFriction ? 0.0f : (ice ? 0.05f : g_bGroundFriction.baseline));
    if (g_bBraking.resolved) write_bound_held_locked(g_moveComp, g_bBraking, noFriction, 0.0f);
    if (g_bFov.resolved && g_camMgr && obj_valid_locked(g_camMgr)) {
        const ModState* fs = state_locked("visuals_fov");
        const float defFov = (fs && fs->defInit) ? fs->defValue : 90.f;
        const float fov = (fs && std::isfinite(fs->value)) ? std::clamp(fs->value, 1.f, 179.f) : defFov;
        write_bound_held_locked(g_camMgr, g_bFov, std::fabs(fov - defFov) > 0.05f, fov);
    }
}

int active_mod_count_locked() {
    int active = 0;
    for (const auto& kv : g_modStates) {
        const ModState& s = kv.second;
        if (!s.defInit) continue;
        if (s.type == 0 && s.on != s.defOn) ++active;
        else if (s.type == 1 && s.cycle != s.defCycle) ++active;
        else if (s.type == 3 && std::fabs(s.value - s.defValue) > (std::fabs(s.defValue) * 0.001f + 0.0005f)) ++active;
    }
    return active;
}

void ensure_init_locked() {
    if (g_inited) return;
    g_inited = true;
    probe_pvm();
    find_unreal_locked();
    refresh_maps_locked();
    PV_SDK_LOG("init: libUnreal=%s base=0x%llx size=%zu MB pvm=%d", g_unrealBase ? "yes" : "no",
               (unsigned long long) g_unrealBase, g_unrealSize >> 20, g_usePvm ? 1 : 0);
}

void discover_all_locked() {
    if (!g_unrealBase) find_unreal_locked();
    refresh_maps_locked();
    if (!g_unrealBase) return;
    discover_gobjects_locked();
    discover_name_pool_locked();
    detect_layout_locked();
    if (g_objects.ok && g_names.ok && g_layout.valid) {
        clear_local_locked();
        resolve_local_locked();
    }
    PV_SDK_LOG("scan: gobjects=%d n=%d @lib+0x%llx names=%d blocks=%d layout=%d", g_objects.ok ? 1 : 0,
               g_objects.numElements,
               g_objects.globalAddr ? (unsigned long long) (g_objects.globalAddr - g_unrealBase) : 0ull,
               g_names.ok ? 1 : 0, g_names.usedBlocks, g_layout.valid ? 1 : 0);
}

std::string build_report_locked() {
    char buf[1536];
    int off = 0;
    auto add = [&](const char* fmt, ...) {
        if (off >= int(sizeof(buf)) - 8) return;
        va_list ap;
        va_start(ap, fmt);
        const int n = std::vsnprintf(buf + off, sizeof(buf) - size_t(off), fmt, ap);
        va_end(ap);
        if (n > 0) off += std::min(n, int(sizeof(buf)) - 1 - off);
    };
    add("libUnreal.so base=0x%llx span=%zuMB rw=%zuKB maps=%zu\n", (unsigned long long) g_unrealBase,
        g_unrealSize >> 20, g_unrealWritableBytes >> 10, g_maps.readable.size());
    if (g_objects.ok) {
        add("GObjects @lib+0x%llx n=%d chunks=%d/%d samples=%d cand=%d\n",
            (unsigned long long) (g_objects.globalAddr - g_unrealBase), g_objects.numElements,
            g_objects.numChunks, g_objects.maxChunks, g_objects.validSamples, g_objects.candidates);
    } else {
        add("GObjects: scan did not validate a candidate\n");
    }
    if (g_names.ok) {
        add("Names @lib+0x%llx blocks=%d entries=%d layout=%s\n",
            (unsigned long long) (g_names.tableAddr - g_unrealBase), g_names.usedBlocks, g_names.block0Entries,
            g_layout.valid ? (g_layout.chain ? "chain" : "plain") : "none");
    } else {
        add("Names: FNamePool block table not validated\n");
    }
    add("%s\n", g_localSummary.c_str());
    add("Bindings %d/%d movement, FOV=%s | tracked=%zu active=%d\n", mapped_movement_count_locked(),
        kMovementModTotal, g_bFov.resolved ? "yes" : "no", g_modStates.size(), active_mod_count_locked());
    return std::string(buf, size_t(off));
}

void rebuild_report_locked() { g_report = build_report_locked(); }

}  // namespace

void init() {
    std::lock_guard<std::mutex> lock(g_mutex);
    ensure_init_locked();
    if (g_unrealBase && (!g_objects.ok || !g_names.ok)) discover_all_locked();
    rebuild_report_locked();
}

void tick() {
    ++g_ticks;
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_inited) ensure_init_locked();
    if (!g_unrealBase) {
        if ((g_ticks.load() % 120u) == 1u) {
            find_unreal_locked();
            refresh_maps_locked();
        }
        return;
    }
    const bool ready = g_objects.ok && g_names.ok && g_layout.valid;
    if (!ready) {
        if ((g_ticks.load() % 450u) == 1u) discover_all_locked();
        if ((g_ticks.load() % 300u) == 0u) rebuild_report_locked();
        return;
    }
    if ((g_ticks.load() % 120u) == 0u) refresh_maps_locked();
    refresh_chunks_locked();
    if (!g_moveComp || !verify_local_locked()) {
        if (g_ticks.load() >= g_nextResolveTick) {
            resolve_local_locked();
            g_nextResolveTick = g_ticks.load() + 60u;
            rebuild_report_locked();
        }
        return;
    }
    if (g_dumpRequested) {
        g_dumpRequested = false;
        dump_actors_locked();
    }
    // Apply every frame while a bound mod is active so held values (camera FOV,
    // movement speeds) stay in place even when the game rewrites them on its
    // own tick. Idle frames skip reflection work entirely.
    const bool wasDirty = g_dirty;
    if (wasDirty || bound_mod_active_locked()) apply_mods_locked();
    if (wasDirty || (g_ticks.load() % 30u) == 0u) rebuild_report_locked();
}

void on_mod_changed(const char* categoryId, const char* modId, int type, bool on, int cycleIndex, float value) {
    if (!modId) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    auto it = g_modStates.find(modId);
    bool existed = it != g_modStates.end();
    bool changed = false;
    if (!existed) {
        ModState st;
        st.category = categoryId ? categoryId : "";
        st.defInit = true;
        st.defOn = on;
        st.defCycle = cycleIndex;
        st.defValue = value;
        st.type = type;
        st.on = on;
        st.cycle = cycleIndex;
        st.value = value;
        g_modStates.emplace(modId, std::move(st));
    } else {
        ModState& st = it->second;
        changed = st.on != on || st.cycle != cycleIndex || std::fabs(st.value - value) > 0.0001f || st.type != type;
        if (std::strcmp(modId, "engine_dumpobjects") == 0 && on && !st.on) g_dumpRequested = true;
        st.type = type;
        st.on = on;
        st.cycle = cycleIndex;
        st.value = value;
    }
    g_dirty = true;
    if (changed) {
        PV_SDK_LOG("mod %s/%s -> type=%d on=%d cycle=%d value=%.3f", categoryId ? categoryId : "?", modId, type,
                   on ? 1 : 0, cycleIndex, value);
    }
}

void on_mod_action(const char* categoryId, const char* modId) {
    if (!modId) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    PV_SDK_LOG("action %s/%s", categoryId ? categoryId : "?", modId);
    if (std::strcmp(modId, "engine_exec_test") == 0 && !g_inited) {
        ensure_init_locked();
    }
    g_dirty = true;
}

void reset_all() {
    std::lock_guard<std::mutex> lock(g_mutex);
    for (auto& kv : g_modStates) {
        ModState& s = kv.second;
        if (!s.defInit) continue;
        s.on = s.defOn;
        s.cycle = s.defCycle;
        s.value = s.defValue;
    }
    g_dirty = true;
    if (g_moveComp && verify_local_locked()) apply_mods_locked();
    PV_SDK_LOG("all feature state reset");
}

const char* status() {
    static thread_local char text[320];
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_inited) ensure_init_locked();
    if (!g_unrealBase) {
        std::snprintf(text, sizeof(text), "UE: libUnreal.so not loaded | tracked=%zu", g_modStates.size());
    } else if (!g_objects.ok || !g_names.ok || !g_layout.valid) {
        std::snprintf(text, sizeof(text), "UE: scanning (%s%s%s) rw=%zuKB | tracked=%zu",
                      g_objects.ok ? "obj " : "", g_names.ok ? "names " : "", g_layout.valid ? "layout" : "",
                      g_unrealWritableBytes >> 10, g_modStates.size());
    } else {
        std::snprintf(text, sizeof(text), "UE: %d objs, %d name blocks | mapped=%d/%d | tracked=%zu active=%d",
                      g_objects.numElements, g_names.usedBlocks, mapped_movement_count_locked(), kMovementModTotal,
                      g_modStates.size(), active_mod_count_locked());
    }
    return text;
}

const char* probe_report() {
    static thread_local char text[1536];
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_inited) ensure_init_locked();
    if (g_report.empty()) {
        std::snprintf(text, sizeof(text), "Unreal scan pending (base=0x%llx sizes=%zuKB). Use Run Engine Probe.",
                      (unsigned long long) g_unrealBase, g_unrealWritableBytes >> 10);
        return text;
    }
    std::snprintf(text, sizeof(text), "%s", g_report.c_str());
    return text;
}

const char* run_probe() {
    static thread_local char text[1536];
    std::lock_guard<std::mutex> lock(g_mutex);
    ensure_init_locked();
    discover_all_locked();
    rebuild_report_locked();
    std::snprintf(text, sizeof(text), "%s", g_report.c_str());
    return text;
}

}  // namespace pvsdk
