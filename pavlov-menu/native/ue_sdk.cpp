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
#include <cctype>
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
// UE 5.1 FNameEntryAllocator uses 128 KB blocks. FNameEntryId stores the
// block in the high 16 bits and the byte offset / 2 in the low 16 bits
// (entries are 2-byte aligned, which is what lets 128 KB fit in 16 bits).
constexpr u32 kNameBlockSize = 128u * 1024u;
constexpr u32 kNameOffsetScale = 2u;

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
bool write_i32(uintptr_t a, i32 v) { return write_u32(a, u32(v)); }
bool write_u8(uintptr_t a, u8 v) {
    if (!range_contains(g_maps.writable, a, sizeof(u8))) return false;
    std::memcpy(reinterpret_cast<void*>(a), &v, sizeof(u8));
    return true;
}
bool write_u16(uintptr_t a, u16 v) {
    if (!range_contains(g_maps.writable, a, sizeof(u16))) return false;
    std::memcpy(reinterpret_cast<void*>(a), &v, sizeof(u16));
    return true;
}
bool write_f64(uintptr_t a, double v) {
    if (!range_contains(g_maps.writable, a, sizeof(double))) return false;
    std::memcpy(reinterpret_cast<void*>(a), &v, sizeof(double));
    return true;
}
bool write_mem_doubles(uintptr_t a, const double v[3]) {
    if (!range_contains(g_maps.writable, a, sizeof(double) * 3)) return false;
    std::memcpy(reinterpret_cast<void*>(a), v, sizeof(double) * 3);
    return true;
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
        // UE5 FName entries are packed without a NUL terminator; the header
        // carries the exact length. Entries are only 2-byte aligned.
        stride = align2(2 + size_t(len));
        if (stride > avail) return false;
        out.resize(len);
        if (!safe_read(entry + 2, out.data(), len)) return false;
        for (u8 c : out) {
            if (!plausible_ansi_char(c)) return false;
        }
    } else {
        stride = align2(2 + size_t(len) * 2);
        if (stride > avail) return false;
        out.clear();
        out.reserve(len);
        for (u32 i = 0; i < len; ++i) {
            u16 ch = 0;
            if (!read_u16(entry + 2 + size_t(i) * 2, ch, safe)) return false;
            if (ch < 0x20 || ch >= 0x7f) return false;
            out.push_back(char(ch));
        }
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
    char none[4] = {};
    if (!read_mem(block + 2, none, 4) || std::memcmp(none, "None", 4) != 0) return false;
    // "None" occupies 2 + 4 = 6 bytes (align2 keeps it at 6); entries carry no
    // NUL terminator and each following entry starts at align2(2 + len).
    size_t off = align2(2 + size_t(len));
    while (off < kNameBlockSize && entriesOut < 512) {
        std::string name;
        size_t stride = 0;
        if (!decode_name_entry(block + off, kNameBlockSize - off, name, stride, false)) break;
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
            char tag[4] = {};
            if (!read_mem(block0 + 2, tag, 4) || std::memcmp(tag, "None", 4) != 0) continue;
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
    const u32 offset = (id & 0xFFFFu) * kNameOffsetScale;
    if (blockIdx >= u32(kMaxNameBlocksSanity)) return false;
    u64 blockPtr = 0;
    if (!read_u64(g_names.tableAddr + size_t(blockIdx) * 8, blockPtr, false) || !blockPtr) return false;
    const uintptr_t block = uintptr_t(blockPtr);
    if (!readable_fast(block, 2)) return false;
    if (offset >= kNameBlockSize) return false;
    size_t stride = 0;
    if (!decode_name_entry(block + offset, kNameBlockSize - offset, out, stride, false)) return false;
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
    cand.ok = true;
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

bool class_is_a_locked(uintptr_t cls, const char* className) {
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

bool is_a_locked(uintptr_t obj, const char* className) {
    return class_is_a_locked(obj_class_locked(obj), className);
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

struct BoundInt {
    const char* modName = nullptr;
    FieldInfo field;
    bool resolved = false;
    i32 baseline = 0;
    bool wasDriven = false;
    i32 last = 0;
};

struct BoundBool {
    const char* modName = nullptr;
    FieldInfo field;
    bool resolved = false;
    u8 baseline = 0;
    bool wasDriven = false;
};

std::unordered_map<std::string, ModState> g_modStates;
bool g_dirty = true;
bool g_dumpRequested = false;
uintptr_t g_localPc = 0;
uintptr_t g_localPawn = 0;
uintptr_t g_moveComp = 0;
uintptr_t g_camMgr = 0;
uintptr_t g_healthComp = 0;
uintptr_t g_localPs = 0;
uintptr_t g_rightCtrl = 0;
uintptr_t g_leftCtrl = 0;
uintptr_t g_headCam = 0;
uintptr_t g_rootComp = 0;
unsigned g_nextResolveTick = 0;
std::string g_localSummary = "local player not resolved";
std::string g_report;
bool g_dumpedLocalProps = false;

BoundFloat g_bWalk, g_bCrouch, g_bGravity, g_bAirControl, g_bGroundFriction, g_bBraking, g_bFov;
BoundFloat g_bHealth, g_bDamageMul, g_bSprintMul, g_bStepHeight, g_bInstantStop;
BoundInt g_bArmour, g_bHelmet, g_bCash, g_bRespawn;
BoundBool g_bInvul, g_bHealthDead;
FieldInfo g_fMaxHealth, g_fVelocity, g_fTriggerRatio, g_fLeftTriggerRatio, g_fRespawnExtra;
bool g_hasMaxHealth = false, g_hasVelocity = false, g_hasTriggerRatio = false;
bool g_hasLeftTriggerRatio = false, g_hasRespawnExtra = false;
bool g_respawnExtraDriven = false;
std::vector<EspTarget> g_espTargets;

// Cached player/pawn targets shared by ESP and aim assistance. Refreshing the
// actor list is throttled; projection happens every tick from the live root /
// head-camera transforms.
struct AimActor {
    uintptr_t actor = 0;
    uintptr_t root = 0;
    uintptr_t head = 0;
    uintptr_t ps = 0;
    uintptr_t healthComp = 0;
    uintptr_t teamObj = 0;
    i32 healthOff = -1;
    i32 maxHealthOff = -1;
    i32 teamOff = -1;
    std::string name;
};

struct AimPoint {
    double pos[3] = {0, 0, 0};
    float sx = 0.5f, sy = 0.5f;
    float distance = 0.f;
    bool enemy = true;
    uintptr_t actor = 0;
};

std::vector<AimActor> g_aimActors;
std::vector<AimPoint> g_aimPoints;
unsigned g_nextAimScanTick = 0;

struct CachedBullet {
    uintptr_t obj = 0;
    uintptr_t cls = 0;
    float baseDamage = 0.f;
    bool damageCaptured = false;
};
std::vector<CachedBullet> g_bulletCache;
unsigned g_nextBulletScanTick = 0;

// Baseline values for the currently held weapon so recoil / spread / magazine
// edits are restored cleanly when the toggle is released or the gun changes.
struct GunBaseline {
    uintptr_t gun = 0;
    uintptr_t mag = 0;
    bool valid = false;
    bool recoilMulDriven = false;
    bool spreadDriven = false;
    bool magDriven = false;
    float recoil = 0.f, pivotRecoil = 0.f, recoilMul = 1.f;
    float spread = 0.f, evenSpread = 0.f;
    i32 maxBullets = 0;
};
GunBaseline g_gunBase;
constexpr int kMovementModTotal = 10;  // speed, sprint, crouch, gravity, aircontrol, friction, braking, step, stop, fly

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

float slider_value_locked(const char* id, float defVal) {
    const ModState* s = state_locked(id);
    if (!s || !std::isfinite(s->value)) return defVal;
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

bool ammo_refill_active_locked() {
    return toggle_locked("combat_infiniteammo") || toggle_locked("combat_infinitereserve") ||
           toggle_locked("combat_instantreload") || toggle_locked("weapons_infammo") ||
           toggle_locked("weapons_infreserve") || toggle_locked("weapons_infmag") ||
           toggle_locked("weapons_infshells") || toggle_locked("weapons_instantreload") ||
           toggle_locked("weapons_noreload") || toggle_locked("weapons_autoreload");
}

void clear_float_binding_locked(BoundFloat& b, const char* modName) {
    b = BoundFloat{};
    b.modName = modName;
}

void clear_int_binding_locked(BoundInt& b, const char* modName) {
    b = BoundInt{};
    b.modName = modName;
}

void clear_bool_binding_locked(BoundBool& b, const char* modName) {
    b = BoundBool{};
    b.modName = modName;
}

bool capture_float_binding_locked(uintptr_t obj, const char* prop, BoundFloat& b, const char* modName) {
    clear_float_binding_locked(b, modName);
    if (!obj || !obj_valid_locked(obj)) return false;
    FieldInfo fi;
    if (!find_property_locked(obj_class_locked(obj), prop, fi)) return false;
    if (fi.className != "FloatProperty") return false;
    float cur = 0.f;
    if (!get_float_field_locked(obj, fi, cur) || !std::isfinite(cur)) return false;
    b.field = fi;
    b.baseline = cur;
    b.resolved = true;
    return true;
}

bool capture_int_binding_locked(uintptr_t obj, const char* prop, BoundInt& b, const char* modName) {
    clear_int_binding_locked(b, modName);
    if (!obj || !obj_valid_locked(obj)) return false;
    FieldInfo fi;
    if (!find_property_locked(obj_class_locked(obj), prop, fi)) return false;
    if (fi.className != "IntProperty") return false;
    i32 cur = 0;
    if (!read_i32(obj + fi.offset, cur)) return false;
    b.field = fi;
    b.baseline = cur;
    b.resolved = true;
    return true;
}

bool capture_bool_binding_locked(uintptr_t obj, const char* prop, BoundBool& b, const char* modName) {
    clear_bool_binding_locked(b, modName);
    if (!obj || !obj_valid_locked(obj)) return false;
    FieldInfo fi;
    if (!find_property_locked(obj_class_locked(obj), prop, fi)) return false;
    if (fi.className != "BoolProperty") return false;
    u8 cur = 0;
    if (!read_val<u8>(obj + fi.offset, cur, false)) return false;
    b.field = fi;
    b.baseline = cur;
    b.resolved = true;
    return true;
}

void clear_bindings_locked() {
    clear_float_binding_locked(g_bWalk, "movement_speed");
    clear_float_binding_locked(g_bCrouch, "movement_crouch");
    clear_float_binding_locked(g_bGravity, "movement_gravity");
    clear_float_binding_locked(g_bAirControl, "movement_aircontrol");
    clear_float_binding_locked(g_bGroundFriction, "movement_nofriction");
    clear_float_binding_locked(g_bBraking, "movement_nofriction");
    clear_float_binding_locked(g_bFov, "visuals_fov");
    clear_float_binding_locked(g_bHealth, "player_godmode");
    clear_float_binding_locked(g_bDamageMul, "player_godmode");
    clear_float_binding_locked(g_bSprintMul, "movement_sprint");
    clear_float_binding_locked(g_bStepHeight, "movement_stepheight");
    clear_float_binding_locked(g_bInstantStop, "movement_instantstop");
    clear_int_binding_locked(g_bArmour, "player_infinitearmor");
    clear_int_binding_locked(g_bHelmet, "player_infinitearmor");
    clear_int_binding_locked(g_bCash, "player_infinitecash");
    clear_int_binding_locked(g_bRespawn, "player_instantrespawn");
    clear_bool_binding_locked(g_bInvul, "player_godmode");
    clear_bool_binding_locked(g_bHealthDead, "player_godmode");
    g_fMaxHealth = FieldInfo{};
    g_fVelocity = FieldInfo{};
    g_fTriggerRatio = FieldInfo{};
    g_fLeftTriggerRatio = FieldInfo{};
    g_fRespawnExtra = FieldInfo{};
    g_hasMaxHealth = g_hasVelocity = g_hasTriggerRatio = false;
    g_hasLeftTriggerRatio = g_hasRespawnExtra = false;
    g_respawnExtraDriven = false;
}

void clear_local_locked() {
    g_localPc = g_localPawn = g_moveComp = g_camMgr = 0;
    g_healthComp = g_localPs = g_rightCtrl = g_leftCtrl = g_headCam = g_rootComp = 0;
    clear_bindings_locked();
    g_espTargets.clear();
    g_aimPoints.clear();
    g_aimActors.clear();
    g_nextAimScanTick = 0;
    g_bulletCache.clear();
    g_nextBulletScanTick = 0;
    g_gunBase = GunBaseline{};
    g_localSummary = "local player not resolved";
    g_dumpedLocalProps = false;
}

// Reads an Unreal FString (TArray<TCHAR>) without assuming whether this
// Android build uses 2-byte or 4-byte TCHARs. Names in Pavlov are ASCII.
bool read_fstring_locked(uintptr_t addr, std::string& out) {
    u64 data = 0;
    i32 num = 0;
    if (!read_u64(addr, data) || !read_i32(addr + 8, num)) return false;
    if (!data || num <= 0 || num > 512) return false;
    const uintptr_t p = uintptr_t(data);
    if (!readable_fast(p, size_t(num) * 2)) return false;
    u8 b2 = 0, b3 = 0;
    read_val<u8>(p + 2, b2, false);
    read_val<u8>(p + 3, b3, false);
    std::string s;
    if (b2 == 0 && b3 == 0) {
        if (!readable_fast(p, size_t(num) * 4)) return false;
        for (i32 i = 0; i < num - 1; ++i) {
            u32 ch = 0;
            if (!read_u32(p + size_t(i) * 4, ch)) break;
            if (!ch) break;
            if (ch >= 0x20 && ch < 0x7f) s.push_back(char(ch));
        }
    } else {
        for (i32 i = 0; i < num - 1; ++i) {
            u16 ch = 0;
            if (!read_u16(p + size_t(i) * 2, ch)) break;
            if (!ch) break;
            if (ch >= 0x20 && ch < 0x7f) s.push_back(char(ch));
        }
    }
    if (s.empty()) return false;
    out = std::move(s);
    return true;
}

void capture_movement_bindings_locked() {
    clear_bindings_locked();
    if (!g_localPc || !g_localPawn) return;
    if (g_moveComp && obj_valid_locked(g_moveComp)) {
        capture_float_binding_locked(g_moveComp, "MaxWalkSpeed", g_bWalk, "movement_speed");
        capture_float_binding_locked(g_moveComp, "SprintSpeedMultiplier", g_bSprintMul, "movement_sprint");
        capture_float_binding_locked(g_moveComp, "MaxWalkSpeedCrouched", g_bCrouch, "movement_crouch");
        capture_float_binding_locked(g_moveComp, "GravityScale", g_bGravity, "movement_gravity");
        capture_float_binding_locked(g_moveComp, "AirControl", g_bAirControl, "movement_aircontrol");
        capture_float_binding_locked(g_moveComp, "GroundFriction", g_bGroundFriction, "movement_nofriction");
        capture_float_binding_locked(g_moveComp, "BrakingFrictionFactor", g_bBraking, "movement_nofriction");
        capture_float_binding_locked(g_moveComp, "MaxStepHeight", g_bStepHeight, "movement_stepheight");
        capture_float_binding_locked(g_moveComp, "BrakingDecelerationWalking", g_bInstantStop,
                                     "movement_instantstop");
        FieldInfo vel;
        if (find_property_locked(obj_class_locked(g_moveComp), "Velocity", vel) &&
            vel.className == "StructProperty") {
            g_fVelocity = vel;
            g_hasVelocity = true;
        }
    }
    if (g_healthComp && obj_valid_locked(g_healthComp)) {
        capture_float_binding_locked(g_healthComp, "Health", g_bHealth, "player_godmode");
        FieldInfo mh;
        if (find_property_locked(obj_class_locked(g_healthComp), "MaxHealth", mh) &&
            mh.className == "FloatProperty") {
            g_fMaxHealth = mh;
            g_hasMaxHealth = true;
        }
        capture_bool_binding_locked(g_healthComp, "bDead", g_bHealthDead, "player_godmode");
        capture_float_binding_locked(g_healthComp, "DamageMultiplier", g_bDamageMul, "player_godmode");
    }
    if (g_localPawn && obj_valid_locked(g_localPawn)) {
        capture_bool_binding_locked(g_localPawn, "bInvulnerable", g_bInvul, "player_godmode");
        capture_int_binding_locked(g_localPawn, "Armour", g_bArmour, "player_infinitearmor");
        capture_int_binding_locked(g_localPawn, "HelmetArmour", g_bHelmet, "player_infinitearmor");
    }
    if (g_localPs && obj_valid_locked(g_localPs)) {
        capture_int_binding_locked(g_localPs, "Cash", g_bCash, "player_infinitecash");
        capture_int_binding_locked(g_localPs, "RespawnCountdown", g_bRespawn, "player_instantrespawn");
        FieldInfo er;
        if (find_property_locked(obj_class_locked(g_localPs), "ExtraRespawnCountdown", er) &&
            er.className == "FloatProperty") {
            g_fRespawnExtra = er;
            g_hasRespawnExtra = true;
        }
    }
    if (g_rightCtrl && obj_valid_locked(g_rightCtrl)) {
        FieldInfo tr;
        if (find_property_locked(obj_class_locked(g_rightCtrl), "TriggerRatio", tr) &&
            tr.className == "FloatProperty") {
            g_fTriggerRatio = tr;
            g_hasTriggerRatio = true;
        }
    }
    if (g_leftCtrl && obj_valid_locked(g_leftCtrl)) {
        FieldInfo tr;
        if (find_property_locked(obj_class_locked(g_leftCtrl), "TriggerRatio", tr) &&
            tr.className == "FloatProperty") {
            g_fLeftTriggerRatio = tr;
            g_hasLeftTriggerRatio = true;
        }
    }
    std::string pcName, pawnName, moveName, moveCls;
    obj_name_locked(g_localPc, pcName);
    obj_name_locked(g_localPawn, pawnName);
    if (g_moveComp) {
        obj_name_locked(g_moveComp, moveName);
        obj_class_name_locked(g_moveComp, moveCls);
    }
    char buf[384];
    std::snprintf(buf, sizeof(buf), "PC=%s Pawn=%s Move=%s(%s) health=%s armor=%s ps=%s", pcName.c_str(),
                  pawnName.c_str(), moveName.c_str(), moveCls.c_str(), g_bHealth.resolved ? "yes" : "no",
                  (g_bArmour.resolved || g_bHelmet.resolved) ? "yes" : "no", g_localPs ? "yes" : "no");
    g_localSummary = buf;
    g_dirty = true;
    PV_SDK_LOG("local: %s", buf);
}

void log_object_props_locked(uintptr_t obj, const char* label) {
    if (!obj_valid_locked(obj)) return;
    std::string on, cn;
    obj_name_locked(obj, on);
    obj_class_name_locked(obj, cn);
    PV_SDK_LOG("props %s: %s (%s) obj=%p", label, on.c_str(), cn.c_str(), (void*) obj);
    uintptr_t cls = obj_class_locked(obj);
    int total = 0;
    for (int depth = 0; depth < 16 && cls; ++depth) {
        std::string clsName;
        if (!obj_name_locked(cls, clsName)) break;
        u64 child = 0;
        if (read_u64(cls + g_layout.childPropsOff, child)) {
            uintptr_t field = uintptr_t(child);
            int guard = 0;
            while (field && guard++ < 4096 && total < 500) {
                if ((field & 7u) || !readable_fast(field, kPropSize)) break;
                std::string fn;
                if (!field_name_locked(field, fn)) break;
                std::string fc;
                field_class_name_locked(field, fc);
                i32 off = -1, ad = 1, es = 0;
                read_i32(field + kPropOffsetOff, off);
                read_i32(field + kPropArrayDimOff, ad);
                read_i32(field + kPropElementSizeOff, es);
                if (off >= 0 && off < 0x200000) {
                    PV_SDK_LOG("  %s | %s : %s off=0x%x dim=%d es=%d", clsName.c_str(), fn.c_str(), fc.c_str(),
                               off, ad, es);
                    ++total;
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
}

void dump_local_props_locked() {
    if (g_dumpedLocalProps) return;
    g_dumpedLocalProps = true;
    if (!g_localPc) return;
    log_object_props_locked(g_localPc, "PC");
    log_object_props_locked(g_localPawn, "Pawn");
    log_object_props_locked(g_moveComp, "MoveComp");
    if (g_camMgr) log_object_props_locked(g_camMgr, "CamMgr");
    uintptr_t ps = 0;
    if (read_object_property_locked(g_localPc, "PlayerState", ps) && obj_valid_locked(ps))
        log_object_props_locked(ps, "PlayerState");
    int comps = 0;
    for_each_object_locked([&](uintptr_t obj) {
        if (comps >= 16) return;
        u64 outer = 0;
        if (!read_u64(obj + kObjOuterOff, outer) || uintptr_t(outer) != g_localPawn) return;
        std::string cn;
        if (!obj_class_name_locked(obj, cn)) return;
        PV_SDK_LOG("component %d: class=%s obj=%p", comps, cn.c_str(), (void*) obj);
        ++comps;
    });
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
    if (moveComp && !obj_valid_locked(moveComp)) moveComp = 0;
    if (moveComp) {
        std::string mcls;
        if (!obj_class_name_locked(moveComp, mcls) || mcls.find("MovementComponent") == std::string::npos)
            moveComp = 0;
    }

    g_localPc = bestPc;
    g_localPawn = bestPawn;
    g_moveComp = moveComp;

    // Optional gameplay components. These are resolved independently of the
    // movement component so health/armor/cash/ESP keep working even if a
    // future Pavlov build changes the movement class.
    uintptr_t ps = 0;
    if (!read_object_property_locked(bestPc, "PlayerState", ps) ||
        !obj_valid_locked(ps))
        read_object_property_locked(bestPawn, "PlayerState", ps);
    if (ps && obj_valid_locked(ps)) g_localPs = ps;
    uintptr_t health = 0;
    if (read_object_property_locked(bestPawn, "HealthComponent", health) && obj_valid_locked(health))
        g_healthComp = health;
    uintptr_t ctrl = 0;
    if (read_object_property_locked(bestPawn, "RightController", ctrl) && obj_valid_locked(ctrl)) g_rightCtrl = ctrl;
    ctrl = 0;
    if (read_object_property_locked(bestPawn, "LeftController", ctrl) && obj_valid_locked(ctrl)) g_leftCtrl = ctrl;
    uintptr_t head = 0;
    if (read_object_property_locked(bestPawn, "HeadCamera", head) && obj_valid_locked(head)) g_headCam = head;
    uintptr_t root = 0;
    if (read_object_property_locked(bestPawn, "RootComponent", root) && obj_valid_locked(root)) g_rootComp = root;

    capture_movement_bindings_locked();
    // Camera manager is optional: used only for the Field of View slider.
    // Resolve it after capture_movement_bindings_locked(), which clears the
    // movement + FOV bindings first.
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
                PV_SDK_LOG("fov: DefaultFOV baseline=%.2f off=0x%x", cur, fi.offset);
            }
        }
    }
    if (!g_bFov.resolved) PV_SDK_LOG("fov: DefaultFOV not resolved");
    dump_local_props_locked();
}

bool verify_local_locked() {
    if (!g_localPc || !g_localPawn) return false;
    if (!obj_valid_locked(g_localPc) || !obj_valid_locked(g_localPawn)) return false;
    if (g_moveComp && !obj_valid_locked(g_moveComp)) return false;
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

void write_int_held_locked(uintptr_t targetObj, BoundInt& b, bool driven, i32 desired) {
    if (!b.resolved || !targetObj) return;
    if (driven) {
        i32 cur = 0;
        if (read_i32(targetObj + b.field.offset, cur) && cur == desired) {
            b.wasDriven = true;
            b.last = cur;
            return;
        }
        if (write_i32(targetObj + b.field.offset, desired)) {
            b.wasDriven = true;
            b.last = desired;
        }
    } else if (b.wasDriven) {
        write_i32(targetObj + b.field.offset, b.baseline);
        b.wasDriven = false;
    }
}

void write_bool_held_locked(uintptr_t targetObj, BoundBool& b, bool driven, bool desired) {
    if (!b.resolved || !targetObj) return;
    const u8 want = desired ? 1 : 0;
    if (driven) {
        u8 cur = 0;
        if (read_val<u8>(targetObj + b.field.offset, cur, false) && cur == want) {
            b.wasDriven = true;
            return;
        }
        if (write_u8(targetObj + b.field.offset, want)) b.wasDriven = true;
    } else if (b.wasDriven) {
        write_u8(targetObj + b.field.offset, b.baseline);
        b.wasDriven = false;
    }
}

bool any_driven_locked() {
    return g_bWalk.wasDriven || g_bCrouch.wasDriven || g_bGravity.wasDriven || g_bAirControl.wasDriven ||
           g_bGroundFriction.wasDriven || g_bBraking.wasDriven || g_bFov.wasDriven || g_bHealth.wasDriven ||
           g_bDamageMul.wasDriven || g_bSprintMul.wasDriven || g_bStepHeight.wasDriven ||
           g_bInstantStop.wasDriven || g_bArmour.wasDriven || g_bHelmet.wasDriven || g_bCash.wasDriven ||
           g_bInvul.wasDriven || g_bHealthDead.wasDriven || g_bRespawn.wasDriven || g_respawnExtraDriven ||
           (g_gunBase.valid && (g_gunBase.recoilMulDriven || g_gunBase.spreadDriven || g_gunBase.magDriven));
}

int active_mod_count_locked();

bool bound_mod_active_locked() {
    if (any_driven_locked()) return true;
    if (active_mod_count_locked() > 0) return true;
    if (g_bWalk.resolved && slider_mul_locked("movement_speed", 1.0f) != 1.0f) return true;
    if (g_bCrouch.resolved && slider_mul_locked("movement_crouch", 1.0f) != 1.0f) return true;
    if (g_bGravity.resolved &&
        (gravity_mul_locked() != 1.0f || toggle_locked("movement_lowgrav") ||
         toggle_locked("movement_nogravity") || toggle_locked("movement_fly")))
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
    if (g_bSprintMul.resolved) ++n;
    if (g_bCrouch.resolved) ++n;
    if (g_bGravity.resolved) ++n;
    if (g_bAirControl.resolved) ++n;
    if (g_bGroundFriction.resolved) ++n;
    if (g_bBraking.resolved) ++n;
    if (g_bStepHeight.resolved) ++n;
    if (g_bInstantStop.resolved) ++n;
    if (g_moveComp && g_hasVelocity) ++n;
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

// ---------------------------------------------------------------------------
// ESP projection and gameplay helpers
// ---------------------------------------------------------------------------
// UE 5.1 USceneComponent::ComponentToWorld (FTransform, double precision):
//   +0x00 FQuat Rotation (4 doubles), +0x20 FVector Translation (3 doubles),
//   +0x40 FVector Scale3D (3 doubles, 16-byte aligned).
constexpr size_t kComponentToWorldOff = 0x260;
constexpr size_t kTransformQuatOff = 0x00;
constexpr size_t kTransformTransOff = 0x20;
constexpr size_t kTransformScaleOff = 0x40;
constexpr double kEspAspect = 1600.0 / 960.0;
constexpr double kEspTanHalfH = 1.0;  // 90 degree horizontal FOV

bool read_component_transform_locked(uintptr_t comp, double t[3], double q[4]) {
    if (!comp || !obj_valid_locked(comp)) return false;
    const uintptr_t base = comp + kComponentToWorldOff;
    if (!readable_fast(base, kTransformScaleOff + sizeof(double) * 3)) return false;
    double rq[4], rt[3], rs[3];
    if (!read_mem(base + kTransformQuatOff, rq, sizeof(rq))) return false;
    if (!read_mem(base + kTransformTransOff, rt, sizeof(rt))) return false;
    if (!read_mem(base + kTransformScaleOff, rs, sizeof(rs))) return false;
    const double qn = rq[0] * rq[0] + rq[1] * rq[1] + rq[2] * rq[2] + rq[3] * rq[3];
    if (!(qn > 0.80 && qn < 1.20)) return false;
    for (int i = 0; i < 4; ++i) {
        if (!std::isfinite(rq[i])) return false;
        q[i] = rq[i];
    }
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(rt[i]) || std::fabs(rt[i]) > 1e8) return false;
        if (!std::isfinite(rs[i])) return false;
        t[i] = rt[i];
    }
    const double s = std::fabs(rs[0]) + std::fabs(rs[1]) + std::fabs(rs[2]);
    if (s < 0.01 || s > 1e4) return false;
    return true;
}

void quat_rotate(const double q[4], const double v[3], double out[3]) {
    const double x = q[0], y = q[1], z = q[2], w = q[3];
    const double tx = 2.0 * (y * v[2] - z * v[1]);
    const double ty = 2.0 * (z * v[0] - x * v[2]);
    const double tz = 2.0 * (x * v[1] - y * v[0]);
    out[0] = v[0] + w * tx + (y * tz - z * ty);
    out[1] = v[1] + w * ty + (z * tx - x * tz);
    out[2] = v[2] + w * tz + (x * ty - y * tx);
}

bool project_point_locked(const double camT[3], const double camQ[4], const double p[3], float& sx, float& sy,
                          float& distM) {
    const double ax[3] = {1, 0, 0}, ay[3] = {0, 1, 0}, az[3] = {0, 0, 1};
    double fwd[3], right[3], up[3];
    quat_rotate(camQ, ax, fwd);
    quat_rotate(camQ, ay, right);
    quat_rotate(camQ, az, up);
    const double dx = p[0] - camT[0], dy = p[1] - camT[1], dz = p[2] - camT[2];
    const double x = dx * fwd[0] + dy * fwd[1] + dz * fwd[2];
    const double y = dx * right[0] + dy * right[1] + dz * right[2];
    const double z = dx * up[0] + dy * up[1] + dz * up[2];
    if (x <= 1.0) return false;
    const double tanV = kEspTanHalfH / kEspAspect;
    const double nx = (y / x) / (2.0 * kEspTanHalfH);
    const double ny = (z / x) / (2.0 * tanV);
    sx = float(0.5 + nx);
    sy = float(0.5 - ny);
    distM = float(std::sqrt(dx * dx + dy * dy + dz * dz) / 100.0);
    return sx > -0.12f && sx < 1.12f && sy > -0.12f && sy < 1.12f;
}

uintptr_t item_from_controller_locked(uintptr_t ctrl) {
    if (!ctrl || !obj_valid_locked(ctrl)) return 0;
    uintptr_t p = 0;
    for (const char* name : {"Grabbed", "Pickup"}) {
        if (read_object_property_locked(ctrl, name, p) && p && obj_valid_locked(p)) return p;
    }
    return 0;
}

uintptr_t gun_from_item_locked(uintptr_t item) {
    if (!item || !obj_valid_locked(item)) return 0;
    std::string cn;
    if (!obj_class_name_locked(item, cn)) return 0;
    if (cn.find("Gun") != std::string::npos) return item;
    uintptr_t gun = 0;
    if (read_object_property_locked(item, "Gun", gun) && gun && obj_valid_locked(gun)) return gun;
    return 0;
}

uintptr_t find_held_gun_locked(bool allowScan) {
    const uintptr_t items[2] = {item_from_controller_locked(g_rightCtrl), item_from_controller_locked(g_leftCtrl)};
    for (uintptr_t it : items) {
        const uintptr_t g = gun_from_item_locked(it);
        if (g) return g;
    }
    if (!allowScan) return 0;
    uintptr_t found = 0;
    for_each_object_locked([&](uintptr_t obj) {
        if (found) return;
        std::string cn;
        if (!obj_class_name_locked(obj, cn) || cn.find("Gun") == std::string::npos) return;
        std::string on;
        if (obj_name_locked(obj, on) && on.rfind("Default__", 0) == 0) return;
        uintptr_t owner = 0;
        if (read_object_property_locked(obj, "Owner", owner) &&
            (owner == g_localPawn || owner == g_rightCtrl || owner == g_leftCtrl)) {
            found = obj;
            return;
        }
        uintptr_t ctrl = 0;
        if (read_object_property_locked(obj, "Controller", ctrl) &&
            (ctrl == g_rightCtrl || ctrl == g_leftCtrl || ctrl == g_localPawn)) {
            found = obj;
            return;
        }
    });
    return found;
}

void restore_gun_baseline_locked() {
    if (g_gunBase.valid && g_gunBase.gun && obj_valid_locked(g_gunBase.gun)) {
        const uintptr_t gun = g_gunBase.gun;
        const uintptr_t cls = obj_class_locked(gun);
        FieldInfo fi;
        if (g_gunBase.recoilMulDriven && find_property_locked(cls, "RecoilMul", fi) &&
            fi.className == "FloatProperty")
            write_f32(gun + fi.offset, g_gunBase.recoilMul);
        if (g_gunBase.spreadDriven) {
            if (find_property_locked(cls, "BulletSpraySpread", fi) && fi.className == "FloatProperty")
                write_f32(gun + fi.offset, g_gunBase.spread);
            if (find_property_locked(cls, "EvenSpread", fi) && fi.className == "FloatProperty")
                write_f32(gun + fi.offset, g_gunBase.evenSpread);
        }
        if (g_gunBase.magDriven && g_gunBase.mag && obj_valid_locked(g_gunBase.mag)) {
            FieldInfo mi;
            if (find_property_locked(obj_class_locked(g_gunBase.mag), "MaxBullets", mi) &&
                mi.className == "IntProperty")
                write_i32(g_gunBase.mag + mi.offset, g_gunBase.maxBullets);
        }
    }
    g_gunBase = GunBaseline{};
}

void capture_gun_baseline_locked(uintptr_t gun) {
    g_gunBase = GunBaseline{};
    if (!gun || !obj_valid_locked(gun)) return;
    g_gunBase.gun = gun;
    g_gunBase.valid = true;
    g_gunBase.recoilMul = 1.f;
    const uintptr_t cls = obj_class_locked(gun);
    FieldInfo fi;
    auto readFloat = [&](const char* name, float& out) {
        if (find_property_locked(cls, name, fi) && fi.className == "FloatProperty")
            return read_val(gun + fi.offset, out, false);
        return false;
    };
    readFloat("Recoil", g_gunBase.recoil);
    readFloat("DynamicPivotRecoil", g_gunBase.pivotRecoil);
    readFloat("RecoilMul", g_gunBase.recoilMul);
    readFloat("BulletSpraySpread", g_gunBase.spread);
    readFloat("EvenSpread", g_gunBase.evenSpread);
    uintptr_t mag = 0;
    if (read_object_property_locked(gun, "Magazine", mag) && obj_valid_locked(mag)) {
        g_gunBase.mag = mag;
        if (find_property_locked(obj_class_locked(mag), "MaxBullets", fi) && fi.className == "IntProperty")
            read_i32(mag + fi.offset, g_gunBase.maxBullets);
    }
}

void apply_ammo_locked(uintptr_t gun) {
    if (!gun || !obj_valid_locked(gun)) return;
    uintptr_t mag = 0;
    if (read_object_property_locked(gun, "Magazine", mag) && obj_valid_locked(mag)) {
        FieldInfo bi, mi;
        if (find_property_locked(obj_class_locked(mag), "Bullets", bi) && bi.className == "IntProperty" &&
            find_property_locked(obj_class_locked(mag), "MaxBullets", mi) && mi.className == "IntProperty") {
            i32 maxB = 0, cur = 0;
            if (read_i32(mag + mi.offset, maxB) && read_i32(mag + bi.offset, cur) && maxB > 0 && cur < maxB)
                write_i32(mag + bi.offset, maxB);
        }
    }
    uintptr_t st = 0;
    if (read_object_property_locked(gun, "State", st) && obj_valid_locked(st)) {
        FieldInfo bi, ci;
        if (find_property_locked(obj_class_locked(st), "Bullets", bi) && bi.className == "UInt16Property" &&
            find_property_locked(obj_class_locked(st), "ChamberNum", ci) && ci.className == "IntProperty") {
            u16 cur = 0;
            i32 maxC = 0;
            if (read_u16(st + bi.offset, cur) && read_i32(st + ci.offset, maxC) && maxC > 0 && cur < u16(maxC))
                write_u16(st + bi.offset, u16(maxC));
        }
    }
    FieldInfo f;
    if (find_property_locked(obj_class_locked(gun), "bBulletInChamber", f) && f.className == "BoolProperty") {
        u8 v = 0;
        if (read_val<u8>(gun + f.offset, v, false) && !v) write_u8(gun + f.offset, 1);
    }
    if (find_property_locked(obj_class_locked(gun), "bBoltLocked", f) && f.className == "BoolProperty") {
        u8 v = 0;
        if (read_val<u8>(gun + f.offset, v, false) && v) write_u8(gun + f.offset, 0);
    }
}

void apply_gun_mods_locked(uintptr_t gun) {
    const bool noRecoil = toggle_locked("combat_norecoil");
    const bool lowRecoil = toggle_locked("weapons_tinyrecoil");
    const bool noSpread = toggle_locked("combat_nospread") || toggle_locked("weapons_nospread");
    const bool infMag = toggle_locked("weapons_infmag");
    if (!gun || !obj_valid_locked(gun)) {
        if (g_gunBase.valid) restore_gun_baseline_locked();
        return;
    }
    if (!g_gunBase.valid || g_gunBase.gun != gun) {
        if (g_gunBase.valid) restore_gun_baseline_locked();
        capture_gun_baseline_locked(gun);
    }
    const uintptr_t cls = obj_class_locked(gun);
    FieldInfo fi;
    if (noRecoil) {
        // Recoil accumulators are transient runtime values; holding them at zero
        // keeps the muzzle stable without touching weapon configuration stats.
        if (find_property_locked(cls, "Recoil", fi) && fi.className == "FloatProperty")
            write_f32(gun + fi.offset, 0.f);
        if (find_property_locked(cls, "DynamicPivotRecoil", fi) && fi.className == "FloatProperty")
            write_f32(gun + fi.offset, 0.f);
    }
    if (find_property_locked(cls, "RecoilMul", fi) && fi.className == "FloatProperty") {
        const bool driveRecoilMul = noRecoil || lowRecoil;
        const float want = noRecoil ? 0.f : (lowRecoil ? g_gunBase.recoilMul * 0.10f : g_gunBase.recoilMul);
        if (driveRecoilMul && std::fabs(want - g_gunBase.recoilMul) > 0.0005f) {
            write_f32(gun + fi.offset, want);
            g_gunBase.recoilMulDriven = true;
        } else if (g_gunBase.recoilMulDriven) {
            write_f32(gun + fi.offset, g_gunBase.recoilMul);
            g_gunBase.recoilMulDriven = false;
        }
    }
    FieldInfo fs{}, fe{};
    const bool haveSpread = find_property_locked(cls, "BulletSpraySpread", fs) && fs.className == "FloatProperty";
    const bool haveEven = find_property_locked(cls, "EvenSpread", fe) && fe.className == "FloatProperty";
    if (noSpread) {
        if (haveSpread) write_f32(gun + fs.offset, 0.f);
        if (haveEven) write_f32(gun + fe.offset, 0.f);
        if (haveSpread || haveEven) g_gunBase.spreadDriven = true;
    } else if (g_gunBase.spreadDriven) {
        if (haveSpread) write_f32(gun + fs.offset, g_gunBase.spread);
        if (haveEven) write_f32(gun + fe.offset, g_gunBase.evenSpread);
        g_gunBase.spreadDriven = false;
    }
    if (g_gunBase.mag && obj_valid_locked(g_gunBase.mag)) {
        FieldInfo mi;
        if (find_property_locked(obj_class_locked(g_gunBase.mag), "MaxBullets", mi) &&
            mi.className == "IntProperty") {
            if (infMag && g_gunBase.maxBullets > 0) {
                const i32 want = g_gunBase.maxBullets * 8;
                write_i32(g_gunBase.mag + mi.offset, want);
                g_gunBase.magDriven = true;
            } else if (g_gunBase.magDriven) {
                write_i32(g_gunBase.mag + mi.offset, g_gunBase.maxBullets);
                g_gunBase.magDriven = false;
            }
        }
    }
    if (!noRecoil && !lowRecoil && !noSpread && !infMag && !g_gunBase.recoilMulDriven &&
        !g_gunBase.spreadDriven && !g_gunBase.magDriven) {
        g_gunBase = GunBaseline{};
    }
}

// ---------------------------------------------------------------------------
// Target cache, ESP projection and aim-assist helpers
// ---------------------------------------------------------------------------
void scan_aim_actors_locked() {
    g_aimActors.clear();
    if (!g_objects.ok || !g_layout.valid) return;
    std::unordered_map<uintptr_t, int> classFilter;
    for_each_object_locked([&](uintptr_t obj) {
        if (g_aimActors.size() >= 64) return;
        if (obj == g_localPawn) return;
        const uintptr_t cls = obj_class_locked(obj);
        if (!cls) return;
        auto it = classFilter.find(cls);
        int kind = 0;
        if (it != classFilter.end()) {
            kind = it->second;
        } else {
            std::string cn;
            if (obj_class_name_locked(obj, cn)) {
                const bool spectator = cn.find("Spectator") != std::string::npos;
                const bool defaultPawn = cn.find("DefaultPawn") != std::string::npos;
                const bool controller = cn.find("Controller") != std::string::npos;
                if (!spectator && !defaultPawn && !controller &&
                    (cn.find("PavlovPawn") != std::string::npos ||
                     cn.find("BP_Pavlov") != std::string::npos ||
                     cn.find("GhostPawn") != std::string::npos))
                    kind = 1;
            }
            classFilter[cls] = kind;
        }
        if (!kind) return;
        std::string on;
        if (obj_name_locked(obj, on) && on.rfind("Default__", 0) == 0) return;
        AimActor a;
        a.actor = obj;
        if (!read_object_property_locked(obj, "RootComponent", a.root) || !obj_valid_locked(a.root)) return;
        uintptr_t p = 0;
        if (read_object_property_locked(obj, "HeadCamera", p) && obj_valid_locked(p)) a.head = p;
        if (read_object_property_locked(obj, "PlayerState", p) && obj_valid_locked(p)) a.ps = p;
        if (read_object_property_locked(obj, "HealthComponent", p) && obj_valid_locked(p)) a.healthComp = p;
        if (a.ps) {
            FieldInfo f;
            if (find_property_locked(obj_class_locked(a.ps), "PlayerNamePrivate", f) &&
                f.className == "StrProperty") {
                std::string nm;
                if (read_fstring_locked(a.ps + f.offset, nm)) a.name = nm;
            }
        }
        if (a.name.empty()) {
            std::string nm = on;
            const size_t us = nm.rfind('_');
            if (us != std::string::npos && us + 1 < nm.size()) {
                bool digits = true;
                for (size_t k = us + 1; k < nm.size(); ++k) {
                    if (!std::isdigit(static_cast<unsigned char>(nm[k]))) {
                        digits = false;
                        break;
                    }
                }
                if (digits) nm.resize(us);
            }
            a.name = nm;
        }
        if (a.ps) {
            FieldInfo f;
            if (find_property_locked(obj_class_locked(a.ps), "TeamId", f) && f.className == "IntProperty") {
                a.teamObj = a.ps;
                a.teamOff = f.offset;
            }
        }
        if (a.teamOff < 0) {
            FieldInfo f;
            if (find_property_locked(obj_class_locked(obj), "TeamId", f) && f.className == "IntProperty") {
                a.teamObj = obj;
                a.teamOff = f.offset;
            }
        }
        if (a.healthComp) {
            FieldInfo f;
            const uintptr_t hcls = obj_class_locked(a.healthComp);
            if (find_property_locked(hcls, "Health", f) && f.className == "FloatProperty")
                a.healthOff = f.offset;
            if (find_property_locked(hcls, "MaxHealth", f) && f.className == "FloatProperty")
                a.maxHealthOff = f.offset;
        }
        g_aimActors.push_back(std::move(a));
    });
    g_nextAimScanTick = g_ticks.load() + 30u;
}

void refresh_targets_locked() {
    const bool needEsp = toggle_locked("visuals_esp");
    const bool needAim = toggle_locked("combat_aimbot") || toggle_locked("combat_silentaim");
    if (!needEsp && !needAim) {
        g_espTargets.clear();
        g_aimPoints.clear();
        return;
    }
    if (!g_objects.ok || !g_layout.valid || !g_localPc || !g_localPawn) {
        g_espTargets.clear();
        g_aimPoints.clear();
        return;
    }
    if (g_aimActors.empty() || g_ticks.load() >= g_nextAimScanTick) scan_aim_actors_locked();
    double camT[3] = {0, 0, 0}, camQ[4] = {0, 0, 0, 1};
    if (!read_component_transform_locked(g_headCam, camT, camQ)) {
        if (!read_component_transform_locked(g_rootComp, camT, camQ)) {
            g_espTargets.clear();
            g_aimPoints.clear();
            return;
        }
        camT[2] += 64.0;
    }
    int localTeam = -1;
    if (g_localPawn) {
        FieldInfo f;
        if (find_property_locked(obj_class_locked(g_localPawn), "TeamId", f) && f.className == "IntProperty") {
            i32 v = -1;
            if (read_i32(g_localPawn + f.offset, v)) localTeam = v;
        }
    }
    if (localTeam < 0 && g_localPs) {
        FieldInfo f;
        if (find_property_locked(obj_class_locked(g_localPs), "TeamId", f) && f.className == "IntProperty") {
            i32 v = -1;
            if (read_i32(g_localPs + f.offset, v)) localTeam = v;
        }
    }
    const double maxDistCm =
            std::clamp(double(slider_value_locked("visuals_espdistance_limit", 100.f)), 5.0, 300.0) * 100.0;
    const bool teamColors = toggle_locked("visuals_espteam");
    const bool ffa = toggle_locked("fun_ffa");
    const bool forceTeam = toggle_locked("fun_teams");
    std::vector<EspTarget> found;
    std::vector<AimPoint> aimFound;
    for (const auto& a : g_aimActors) {
        if (!obj_valid_locked(a.actor) || !obj_valid_locked(a.root)) continue;
        double pt[3] = {0, 0, 0}, ptq[4] = {0, 0, 0, 1};
        if (!(a.head && obj_valid_locked(a.head) && read_component_transform_locked(a.head, pt, ptq))) {
            if (!read_component_transform_locked(a.root, pt, ptq)) continue;
            pt[2] += 60.0;
        }
        const double dx = pt[0] - camT[0], dy = pt[1] - camT[1], dz = pt[2] - camT[2];
        const double distCm = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distCm > maxDistCm || distCm < 10.0) continue;
        float sx = 0.f, sy = 0.f, distM = 0.f;
        if (!project_point_locked(camT, camQ, pt, sx, sy, distM)) continue;
        int team = -1;
        if (a.teamObj && a.teamOff >= 0) {
            i32 v = -1;
            if (read_i32(a.teamObj + a.teamOff, v)) team = v;
        }
        const bool enemy = forceTeam ? false
                                     : !(teamColors && !ffa && localTeam >= 0 && team >= 0 && team == localTeam);
        float hp = 0.f, maxHp = 0.f;
        if (a.healthComp && a.healthOff >= 0)
            read_val(a.healthComp + a.healthOff, hp, false);
        if (a.healthComp && a.maxHealthOff >= 0)
            read_val(a.healthComp + a.maxHealthOff, maxHp, false);
        EspTarget t{};
        t.x = sx;
        t.y = sy;
        t.distance = distM;
        t.health = hp;
        t.maxHealth = maxHp;
        t.team = team;
        t.enemy = enemy;
        std::snprintf(t.name, sizeof(t.name), "%s", a.name.empty() ? "Player" : a.name.c_str());
        found.push_back(t);
        AimPoint ap;
        ap.pos[0] = pt[0];
        ap.pos[1] = pt[1];
        ap.pos[2] = pt[2];
        ap.sx = sx;
        ap.sy = sy;
        ap.distance = distM;
        ap.enemy = enemy;
        ap.actor = a.actor;
        aimFound.push_back(ap);
    }
    std::sort(found.begin(), found.end(), [](const EspTarget& a, const EspTarget& b) {
        return a.distance < b.distance;
    });
    if (found.size() > 48) found.resize(48);
    g_espTargets = std::move(found);
    g_aimPoints = std::move(aimFound);
}

bool pick_aim_point_locked(double out[3]) {
    if (g_aimPoints.empty()) return false;
    const double fovDeg = std::clamp(double(slider_value_locked("combat_aimbotfov", 25.f)), 1.0, 90.0);
    const double maxTan = std::tan(fovDeg * 3.14159265358979323846 / 180.0);
    bool have = false;
    double best = 1e9;
    for (const auto& ap : g_aimPoints) {
        if (!ap.enemy) continue;
        const double tx = (double(ap.sx) - 0.5) * 2.0;
        const double ty = (0.5 - double(ap.sy)) * 2.0 * (960.0 / 1600.0);
        const double tanAngle = std::sqrt(tx * tx + ty * ty);
        if (tanAngle > maxTan || tanAngle >= best) continue;
        best = tanAngle;
        out[0] = ap.pos[0];
        out[1] = ap.pos[1];
        out[2] = ap.pos[2];
        have = true;
    }
    return have;
}

// ---------------------------------------------------------------------------
// Projectile (VRBullet) reflection cache and per-bullet edits
// ---------------------------------------------------------------------------
struct BulletClassInfo {
    bool isBullet = false;
    i32 shooterOff = -1;
    i32 damageOff = -1;
    i32 movementOff = -1;
    i32 impactedOff = -1;
    i32 penBoolOff = -1;
    i32 penetrationOff = -1;
    i32 vehicleOff = -1;
    i32 impactForceOff = -1;
    i32 maxLifeOff = -1;
    i32 rootOff = -1;
};
std::unordered_map<uintptr_t, BulletClassInfo> g_bulletClassCache;
std::unordered_map<uintptr_t, i32> g_projVelOffCache;

const BulletClassInfo& bullet_info_locked(uintptr_t cls) {
    auto it = g_bulletClassCache.find(cls);
    if (it != g_bulletClassCache.end()) return it->second;
    BulletClassInfo info;
    info.isBullet = class_is_a_locked(cls, "VRBullet");
    if (info.isBullet) {
        FieldInfo f;
        auto off = [&](const char* name, const char* clsName) -> i32 {
            if (find_property_locked(cls, name, f) && f.className == clsName) return f.offset;
            return -1;
        };
        info.shooterOff = off("Shooter", "ObjectProperty");
        info.damageOff = off("Damage", "FloatProperty");
        info.movementOff = off("ProjectileMovement", "ObjectProperty");
        info.impactedOff = off("bImpacted", "BoolProperty");
        info.penBoolOff = off("bPenetratesThinSurfaces", "BoolProperty");
        info.penetrationOff = off("Penetration", "FloatProperty");
        info.vehicleOff = off("VehicleDamage", "FloatProperty");
        info.impactForceOff = off("ImpactForce", "FloatProperty");
        info.maxLifeOff = off("MaxLifeSpan", "FloatProperty");
        info.rootOff = off("RootComponent", "ObjectProperty");
    }
    return g_bulletClassCache.emplace(cls, info).first->second;
}

i32 projectile_velocity_offset_locked(uintptr_t moveObj) {
    const uintptr_t cls = obj_class_locked(moveObj);
    auto it = g_projVelOffCache.find(cls);
    if (it != g_projVelOffCache.end()) return it->second;
    FieldInfo f;
    i32 off = -1;
    if (find_property_locked(cls, "Velocity", f) && f.className == "StructProperty") off = f.offset;
    g_projVelOffCache[cls] = off;
    return off;
}

void apply_bullet_mods_locked() {
    const bool aim = toggle_locked("combat_aimbot") || toggle_locked("combat_silentaim");
    const float dmgMul = std::clamp(slider_mul_locked("combat_damage", 1.0f), 1.0f, 25.0f);
    const bool oneShot = toggle_locked("combat_oneshot");
    const bool pen = toggle_locked("combat_penetration");
    if (!aim && !oneShot && std::fabs(dmgMul - 1.0f) < 0.001f && !pen) {
        g_bulletCache.clear();
        g_nextBulletScanTick = 0;
        return;
    }
    if (!g_objects.ok || !g_layout.valid) return;

    // Full GObjects scans are expensive (80k+ objects). Rediscover VRBullet
    // instances every few ticks and update the cached live projectiles each
    // frame so aim assist stays responsive without a per-frame world scan.
    if (g_ticks.load() >= g_nextBulletScanTick) {
        std::vector<CachedBullet> next;
        for_each_object_locked([&](uintptr_t obj) {
            const uintptr_t cls = obj_class_locked(obj);
            if (!cls) return;
            const BulletClassInfo& bi = bullet_info_locked(cls);
            if (!bi.isBullet) return;
            CachedBullet cb;
            cb.obj = obj;
            cb.cls = cls;
            for (const auto& old : g_bulletCache) {
                if (old.obj == obj) {
                    cb.baseDamage = old.baseDamage;
                    cb.damageCaptured = old.damageCaptured;
                    break;
                }
            }
            next.push_back(cb);
        });
        const bool hadBullets = !next.empty();
        g_bulletCache = std::move(next);
        g_nextBulletScanTick = g_ticks.load() + (hadBullets ? 6u : 4u);
    }

    double targetPos[3] = {0, 0, 0};
    const bool hasTarget = aim && pick_aim_point_locked(targetPos);
    for (auto& cb : g_bulletCache) {
        const uintptr_t obj = cb.obj;
        if (!obj_valid_locked(obj)) continue;
        const BulletClassInfo& bi = bullet_info_locked(cb.cls);
        if (!bi.isBullet || bi.shooterOff < 0) continue;
        u64 shooter = 0;
        if (!read_u64(obj + bi.shooterOff, shooter) || uintptr_t(shooter) != g_localPawn) continue;
        if (bi.impactedOff >= 0) {
            u8 impacted = 0;
            if (read_val<u8>(obj + bi.impactedOff, impacted, false) && impacted) continue;
        }
        if (dmgMul > 1.0001f || oneShot) {
            if (bi.damageOff >= 0) {
                if (!cb.damageCaptured) {
                    float base = 0.f;
                    if (read_val(obj + bi.damageOff, base, false) && std::isfinite(base) && base > 0.f) {
                        cb.baseDamage = base;
                        cb.damageCaptured = true;
                    }
                }
                if (cb.damageCaptured) {
                    float want = cb.baseDamage * dmgMul;
                    if (oneShot) want = std::max(want, 1000.f);
                    float cur = 0.f;
                    if (!read_val(obj + bi.damageOff, cur, false) || std::fabs(want - cur) > 0.001f)
                        write_f32(obj + bi.damageOff, want);
                }
            }
            if (oneShot && bi.vehicleOff >= 0) {
                float cur = 0.f;
                if (read_val(obj + bi.vehicleOff, cur, false) && cur < 1000.f) write_f32(obj + bi.vehicleOff, 1000.f);
            }
        }
        if (pen) {
            if (bi.penBoolOff >= 0) {
                u8 v = 0;
                if (read_val<u8>(obj + bi.penBoolOff, v, false) && !v) write_u8(obj + bi.penBoolOff, 1);
            }
            if (bi.penetrationOff >= 0) {
                float cur = 0.f;
                if (read_val(obj + bi.penetrationOff, cur, false) && cur < 100.f) write_f32(obj + bi.penetrationOff, 100.f);
            }
        }
        if (!hasTarget || bi.movementOff < 0 || bi.rootOff < 0) continue;
        u64 mv = 0, root = 0;
        if (!read_u64(obj + bi.movementOff, mv) || !mv || !read_u64(obj + bi.rootOff, root) || !root) continue;
        const uintptr_t moveObj = uintptr_t(mv);
        const uintptr_t rootObj = uintptr_t(root);
        if (!obj_valid_locked(moveObj) || !obj_valid_locked(rootObj)) continue;
        const i32 velOff = projectile_velocity_offset_locked(moveObj);
        if (velOff < 0) continue;
        double bt[3] = {0, 0, 0}, bq[4] = {0, 0, 0, 1};
        if (!read_component_transform_locked(rootObj, bt, bq)) continue;
        double vel[3] = {0, 0, 0};
        if (!read_mem(moveObj + velOff, vel, sizeof(vel))) continue;
        const double speed = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
        if (!(speed > 100.0) || !std::isfinite(speed)) continue;
        double dx = targetPos[0] - bt[0], dy = targetPos[1] - bt[1], dz = targetPos[2] - bt[2];
        const double dl = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (!(dl > 1.0) || !std::isfinite(dl)) continue;
        dx /= dl;
        dy /= dl;
        dz /= dl;
        const double nv[3] = {dx * speed, dy * speed, dz * speed};
        write_mem_doubles(moveObj + velOff, nv);
    }
}

void apply_mods_locked() {

    g_dirty = false;
    if (!g_localPc || !g_localPawn || !verify_local_locked()) return;

    const bool god = toggle_locked("player_godmode") || toggle_locked("player_infinitehealth");
    if (g_healthComp && obj_valid_locked(g_healthComp)) {
        float maxHealth = g_bHealth.resolved ? g_bHealth.baseline : 100.f;
        if (g_hasMaxHealth) {
            float mh = 0.f;
            if (read_val(g_healthComp + g_fMaxHealth.offset, mh, false) && mh > 0.f) maxHealth = mh;
        }
        if (god && maxHealth <= 0.f) maxHealth = 100.f;
        write_bound_held_locked(g_healthComp, g_bHealth, god, maxHealth);
        if (g_bHealthDead.resolved) write_bool_held_locked(g_healthComp, g_bHealthDead, god, false);
        if (g_bDamageMul.resolved)
            write_bound_held_locked(g_healthComp, g_bDamageMul, god, god ? 0.f : g_bDamageMul.baseline);
    }
    if (g_bInvul.resolved) write_bool_held_locked(g_localPawn, g_bInvul, god, true);

    const bool armor = toggle_locked("player_infinitearmor");
    if (g_bArmour.resolved)
        write_int_held_locked(g_localPawn, g_bArmour, armor, std::max<i32>(g_bArmour.baseline, 100));
    if (g_bHelmet.resolved)
        write_int_held_locked(g_localPawn, g_bHelmet, armor, std::max<i32>(g_bHelmet.baseline, 100));

    if (g_localPs && obj_valid_locked(g_localPs)) {
        const bool cash = toggle_locked("player_infinitecash");
        if (g_bCash.resolved) write_int_held_locked(g_localPs, g_bCash, cash, 99999);
        const bool instantRespawn = toggle_locked("player_instantrespawn");
        if (g_bRespawn.resolved) write_int_held_locked(g_localPs, g_bRespawn, instantRespawn, 0);
        if (g_hasRespawnExtra) {
            if (instantRespawn) {
                write_f32(g_localPs + g_fRespawnExtra.offset, 0.f);
                g_respawnExtraDriven = true;
            } else {
                g_respawnExtraDriven = false;
            }
        }
    }

    // Held-weapon modifiers and ammunition live in the same scan. The full
    // GObjects fallback scan is throttled; the normal path follows the
    // controller's Grabbed/Pickup pointer directly.
    const bool gunModsActive = ammo_refill_active_locked() || toggle_locked("combat_norecoil") ||
                               toggle_locked("weapons_tinyrecoil") || toggle_locked("combat_nospread") ||
                               toggle_locked("weapons_nospread") || toggle_locked("weapons_infmag");
    if (gunModsActive || g_gunBase.valid) {
        const uintptr_t gun = find_held_gun_locked((g_ticks.load() % 30u) == 0u);
        apply_gun_mods_locked(gun);
        if (gun && ammo_refill_active_locked()) apply_ammo_locked(gun);
    }

    apply_bullet_mods_locked();

    if (!g_moveComp || !obj_valid_locked(g_moveComp)) return;
    const float speedMulRaw = slider_mul_locked("movement_speed", 1.0f);
    const float speedMul = toggle_locked("movement_slowwalk") ? std::min(speedMulRaw, 0.35f) : speedMulRaw;
    const float sprintMul = slider_mul_locked("movement_sprint", 1.0f);
    const float crouchMul = slider_mul_locked("movement_crouch", 1.0f);
    const float gravMul = gravity_mul_locked();
    const bool lowGrav = toggle_locked("movement_lowgrav");
    const bool noGrav = toggle_locked("movement_nogravity");
    const bool fly = toggle_locked("movement_fly");
    const bool airControl = toggle_locked("movement_aircontrol");
    const bool noFriction = toggle_locked("movement_nofriction");
    const bool ice = toggle_locked("movement_ice");
    const bool stepHeight = toggle_locked("movement_stepheight");
    const bool instantStop = toggle_locked("movement_instantstop");
    const bool gravDriven = gravMul != 1.0f || lowGrav || noGrav || fly;
    const bool frictionDriven = noFriction || ice;

    if (g_bWalk.resolved)
        write_bound_held_locked(g_moveComp, g_bWalk, speedMul != 1.0f, g_bWalk.baseline * speedMul);
    if (g_bSprintMul.resolved)
        write_bound_held_locked(g_moveComp, g_bSprintMul, sprintMul != 1.0f, g_bSprintMul.baseline * sprintMul);
    if (g_bCrouch.resolved)
        write_bound_held_locked(g_moveComp, g_bCrouch, crouchMul != 1.0f, g_bCrouch.baseline * crouchMul);
    if (g_bGravity.resolved) {
        float grav = gravMul;
        if (lowGrav) grav *= 0.35f;
        if (noGrav || fly) grav = 0.0f;
        write_bound_held_locked(g_moveComp, g_bGravity, gravDriven, g_bGravity.baseline * grav);
    }
    if (g_bAirControl.resolved) write_bound_held_locked(g_moveComp, g_bAirControl, airControl, 1.0f);
    if (g_bGroundFriction.resolved)
        write_bound_held_locked(g_moveComp, g_bGroundFriction, frictionDriven,
                                noFriction ? 0.0f : (ice ? 0.05f : g_bGroundFriction.baseline));
    if (g_bBraking.resolved) write_bound_held_locked(g_moveComp, g_bBraking, noFriction, 0.0f);
    if (g_bStepHeight.resolved)
        write_bound_held_locked(g_moveComp, g_bStepHeight, stepHeight, std::max(g_bStepHeight.baseline, 100.f));
    if (g_bInstantStop.resolved) write_bound_held_locked(g_moveComp, g_bInstantStop, instantStop, 10000.f);
    if (fly && g_hasVelocity) {
        const float speed = std::clamp(slider_value_locked("movement_flyspeed", 8.f), 1.f, 30.f);
        float rt = 0.f, lt = 0.f;
        if (g_rightCtrl && g_hasTriggerRatio) read_val(g_rightCtrl + g_fTriggerRatio.offset, rt, false);
        if (g_leftCtrl && g_hasLeftTriggerRatio) read_val(g_leftCtrl + g_fLeftTriggerRatio.offset, lt, false);
        rt = std::clamp(rt, 0.f, 1.f);
        lt = std::clamp(lt, 0.f, 1.f);
        const double z = double(rt) * speed * 100.0 - double(lt) * speed * 100.0;
        write_f64(g_moveComp + g_fVelocity.offset + 16, z);
    }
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
    if (g_localPawn && obj_valid_locked(g_localPawn)) {
        float hp = 0.f, mh = 0.f;
        i32 armour = -1, helmet = -1, cash = -1;
        if (g_healthComp && g_bHealth.resolved)
            read_val(g_healthComp + g_bHealth.field.offset, hp, false);
        if (g_healthComp && g_hasMaxHealth)
            read_val(g_healthComp + g_fMaxHealth.offset, mh, false);
        if (g_bArmour.resolved) read_i32(g_localPawn + g_bArmour.field.offset, armour);
        if (g_bHelmet.resolved) read_i32(g_localPawn + g_bHelmet.field.offset, helmet);
        if (g_bCash.resolved && g_localPs) read_i32(g_localPs + g_bCash.field.offset, cash);
        add("Local HP=%.0f/%.0f armour=%d helmet=%d cash=%d team=", hp, mh, armour, helmet, cash);
        FieldInfo tf;
        if (find_property_locked(obj_class_locked(g_localPawn), "TeamId", tf) && tf.className == "IntProperty") {
            i32 team = -1;
            if (read_i32(g_localPawn + tf.offset, team)) add("%d", team);
            else add("?");
        } else if (g_localPs &&
                   find_property_locked(obj_class_locked(g_localPs), "TeamId", tf) &&
                   tf.className == "IntProperty") {
            i32 team = -1;
            if (read_i32(g_localPs + tf.offset, team)) add("%d", team);
            else add("?");
        } else {
            add("?");
        }
        add("\n");
    }
    add("Bindings %d/%d movement, FOV=%s, health=%s, armor=%s, cash=%s, ammo=%s, ps=%s | tracked=%zu active=%d esp=%zu\n",
        mapped_movement_count_locked(), kMovementModTotal, g_bFov.resolved ? "yes" : "no",
        g_bHealth.resolved ? "yes" : "no", (g_bArmour.resolved || g_bHelmet.resolved) ? "yes" : "no",
        g_bCash.resolved ? "yes" : "no", g_hasVelocity ? "velocity" : "no", g_localPs ? "yes" : "no",
        g_modStates.size(), active_mod_count_locked(), g_espTargets.size());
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
    if (!g_localPc || !g_localPawn || !verify_local_locked()) {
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
    // movement speeds, ESP markers) stay live even when the game rewrites them
    // on its own tick. Idle frames skip reflection work entirely.
    const bool wasDirty = g_dirty;
    const bool active = bound_mod_active_locked();
    if (wasDirty || active) {
        refresh_targets_locked();
        apply_mods_locked();
    } else {
        g_espTargets.clear();
        g_aimPoints.clear();
    }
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
    if (g_localPc && g_localPawn && verify_local_locked()) apply_mods_locked();
    g_espTargets.clear();
    g_aimPoints.clear();
    g_bulletCache.clear();
    g_nextBulletScanTick = 0;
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

bool esp_active() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return toggle_locked("visuals_esp");
}

EspStyle esp_style() {
    std::lock_guard<std::mutex> lock(g_mutex);
    EspStyle s;
    s.names = toggle_locked("visuals_espnames");
    s.distance = toggle_locked("visuals_espdistance");
    s.health = toggle_locked("visuals_esphealth");
    s.teamColors = toggle_locked("visuals_espteam");
    s.boxes = toggle_locked("visuals_espboxes");
    s.lines = toggle_locked("visuals_esplines");
    return s;
}

int esp_targets(EspTarget* out, int maxTargets) {
    if (!out || maxTargets <= 0) return 0;
    std::lock_guard<std::mutex> lock(g_mutex);
    const int n = std::min<int>(maxTargets, int(g_espTargets.size()));
    for (int i = 0; i < n; ++i) out[i] = g_espTargets[size_t(i)];
    return n;
}

int esp_count() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return int(g_espTargets.size());
}

}  // namespace pvsdk
