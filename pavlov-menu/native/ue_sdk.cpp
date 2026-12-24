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
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <mutex>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <unordered_set>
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

// Reflection field lookups walk a class's linked property list and decode an
// FName per entry. Combat/gun code calls this dozens of times per tick with the
// same class + property pairs, so cache both hits and misses. Cleared whenever
// GObjects / the UStruct layout is rediscovered.
struct PropCacheKey {
    uintptr_t cls = 0;
    u8 len = 0;
    char name[64] = {};
    PropCacheKey() = default;
    PropCacheKey(uintptr_t c, std::string_view n) : cls(c) {
        const size_t copyLen = std::min<size_t>(n.size(), sizeof(name) - 2);
        len = u8(copyLen);
        if (copyLen) std::memcpy(name, n.data(), copyLen);
        name[copyLen] = '\0';
    }
    bool operator==(const PropCacheKey& o) const {
        return cls == o.cls && len == o.len && std::memcmp(name, o.name, len) == 0;
    }
};
struct PropCacheHash {
    static size_t mix(uintptr_t cls, const char* name, size_t len) {
        const size_t h1 = std::hash<uintptr_t>{}(cls);
        const size_t h2 = std::hash<std::string_view>{}(std::string_view(name, len));
        return h1 ^ (h2 + 0x9e3779b97f4a7c15ull + (h1 << 6) + (h1 >> 2));
    }
    size_t operator()(const PropCacheKey& k) const { return mix(k.cls, k.name, k.len); }
};
struct PropCacheEq {
    bool operator()(const PropCacheKey& a, const PropCacheKey& b) const {
        return a.cls == b.cls && a.len == b.len && std::memcmp(a.name, b.name, a.len) == 0;
    }
};
std::unordered_map<PropCacheKey, FieldInfo, PropCacheHash, PropCacheEq> g_propCache;

struct ModStateHash {
    using is_transparent = void;
    size_t operator()(std::string_view s) const noexcept { return std::hash<std::string_view>{}(s); }
    size_t operator()(const std::string& s) const noexcept { return std::hash<std::string_view>{}(s); }
    size_t operator()(const char* s) const noexcept { return std::hash<std::string_view>{}(s ? std::string_view(s) : std::string_view()); }
};
struct ModStateEq {
    using is_transparent = void;
    bool operator()(std::string_view a, std::string_view b) const noexcept { return a == b; }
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
bool write_u64(uintptr_t a, u64 v) {
    if (!range_contains(g_maps.writable, a, sizeof(u64))) return false;
    std::memcpy(reinterpret_cast<void*>(a), &v, sizeof(u64));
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

// Bounded GObjects slice reader used by the incremental bullet/target
// scanners. Scanning a few thousand slots (plus a tail window for freshly
// spawned objects) per tick avoids the huge multi-millisecond spikes caused by
// walking all 80k+ objects on every render frame.
bool object_at_slot_locked(i32 index, uintptr_t& out) {
    if (!g_objects.ok || index < 0 || index >= g_objects.numElements) return false;
    const size_t c = size_t(index) >> kChunkBits;
    if (c >= g_objects.chunks.size()) return false;
    const uintptr_t chunk = g_objects.chunks[c];
    if (!chunk) return false;
    u64 obj = 0;
    if (!read_u64(chunk + size_t(index & i32(kChunkSize - 1)) * kItemStride, obj) || !obj) return false;
    const uintptr_t op = uintptr_t(obj);
    if ((op & 7u) || !readable_fast(op, kObjSize)) return false;
    i32 internal = -1;
    if (!read_i32(op + kObjIndexOff, internal) || internal != index) return false;
    out = op;
    return true;
}

template <typename Fn>
void for_each_object_range_locked(i32 begin, i32 end, Fn&& fn) {
    if (!g_objects.ok) return;
    refresh_chunks_locked();
    begin = std::max<i32>(begin, 0);
    end = std::min<i32>(end, g_objects.numElements);
    for (i32 idx = begin; idx < end; ++idx) {
        uintptr_t op = 0;
        if (object_at_slot_locked(idx, op)) fn(op);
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

// Object addresses can be recycled by the GC while our caches still hold a
// pointer. obj_valid_locked() confirms the slot still points at that address,
// but not that it still holds the same class; cached field offsets and captured
// baselines are only valid when the class also matches.
bool same_object_class_locked(uintptr_t obj, uintptr_t expectedCls) {
    if (!obj || !expectedCls || !obj_valid_locked(obj)) return false;
    return obj_class_locked(obj) == expectedCls;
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

bool find_property_uncached_locked(uintptr_t classObj, const char* propName, FieldInfo& out) {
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

bool find_property_locked(uintptr_t classObj, const char* propName, FieldInfo& out) {
    if (!g_layout.valid || !propName || !classObj) return false;
    const PropCacheKey key{classObj, std::string_view(propName)};
    auto it = g_propCache.find(key);
    if (it != g_propCache.end()) {
        if (it->second.offset < 0) return false;
        out = it->second;
        return true;
    }
    FieldInfo fi;
    if (!find_property_uncached_locked(classObj, propName, fi)) {
        FieldInfo miss;
        miss.offset = -1;
        if (g_propCache.size() < 65536) g_propCache.emplace(key, std::move(miss));
        return false;
    }
    out = fi;
    if (g_propCache.size() < 65536) g_propCache.emplace(key, std::move(fi));
    return true;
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
    unsigned lastLogTick = 0;  // throttles per-drag slider log spam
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
    u8 last = 0;
};

std::unordered_map<std::string, ModState, ModStateHash, ModStateEq> g_modStates;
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
uintptr_t g_vignetteComp = 0;
uintptr_t g_gameState = 0;
unsigned g_nextResolveTick = 0;
std::string g_localSummary = "local player not resolved";
std::string g_report;
bool g_dumpedLocalProps = false;

// ---------------------------------------------------------------------------
// ProcessEvent / UFunction invocation helpers (v0.2.9)
//
// Used for features that must go through the game's own native functions
// instead of raw field writes: Fly Mode's SetMovementMode, the weapon spawner
// (PavlovPawn.Give and fallbacks) and the vehicle spawner
// (PavlovGameMode.SpawnVehicleForPawn / SpawnVehicle).
//
// ProcessEvent itself is resolved from a live UObject's vtable slot 0x268 and
// validated against libUnreal's executable PT_LOAD segment (the known wrapper
// RVA is used only when its AArch64 prologue matches). UFunction objects are
// resolved via the target class's reflected Children chain first and a
// GObjects scan fallback, then validated (class Function, native flag, thunk
// inside libUnreal text) before being cached.
// ---------------------------------------------------------------------------
std::atomic<uintptr_t> g_processEvent{0};
bool g_processEventLogged = false;
std::atomic<bool> g_pumpHookReady{false};
std::atomic<uintptr_t> g_pumpHookTarget{0};

bool in_unreal_exec_locked(uintptr_t addr) {
    if (!addr) return false;
    for (const auto& seg : g_unrealSegs) {
        if ((seg.flags & 1) && addr >= seg.lo && addr < seg.hi) return true;
    }
    return false;
}

bool process_event_prologue_locked(uintptr_t p) {
    if (!in_unreal_exec_locked(p)) return false;
    static const u8 sig[8] = {0xfd, 0x7b, 0xbd, 0xa9, 0xf6, 0x57, 0x01, 0xa9};
    u8 b[8] = {};
    if (!read_mem(p, b, sizeof(b))) return false;
    if (std::memcmp(b, sig, sizeof(sig)) == 0) return true;
    // Once the Frida pump hook attaches, Interceptor.attach rewrites the
    // wrapper entry instructions in place. pavlov_spawn.js resolves the live
    // ProcessEvent address through pv_process_event_addr(), registers it via
    // pv_set_pump_target(), attaches, and only then signals readiness. Accept
    // that exact registered address so game updates that move the wrapper keep
    // working without a hardcoded RVA.
    const uintptr_t target = g_pumpHookTarget.load(std::memory_order_acquire);
    return g_pumpHookReady.load(std::memory_order_acquire) && target && p == target;
}

bool resolve_process_event_locked() {
    const uintptr_t cachedPe = g_processEvent.load(std::memory_order_acquire);
    if (cachedPe && in_unreal_exec_locked(cachedPe)) return true;
    g_processEvent.store(0, std::memory_order_release);
    const uintptr_t candidates[] = {g_localPc, g_localPawn, g_gameState, g_moveComp};
    for (uintptr_t obj : candidates) {
        if (!obj || !obj_valid_locked(obj)) continue;
        u64 vt = 0;
        if (!read_u64(obj, vt) || !vt || (uintptr_t(vt) & 7u)) continue;
        if (!readable_fast(uintptr_t(vt) + 0x270, 8)) continue;
        u64 slot = 0;
        if (!read_u64(uintptr_t(vt) + 0x268, slot) || !slot) continue;
        if (process_event_prologue_locked(uintptr_t(slot))) {
            g_processEvent.store(uintptr_t(slot), std::memory_order_release);
            return true;
        }
    }
    const uintptr_t fallback = g_unrealBase ? g_unrealBase + 0x645d044 : 0;
    if (process_event_prologue_locked(fallback)) {
        g_processEvent.store(fallback, std::memory_order_release);
        return true;
    }
    if (!g_processEventLogged) {
        g_processEventLogged = true;
        PV_SDK_LOG("pe: ProcessEvent wrapper unresolved (no vtable slot/prologue match)");
    }
    return false;
}

struct UFuncInfo {
    uintptr_t fn = 0;
    u16 parmsSize = 0;
    u16 retOff = 0xFFFF;
    u32 flags = 0;
    uintptr_t ownerClass = 0;
    unsigned nextRetryTick = 0;
};
std::unordered_map<std::string, UFuncInfo> g_ufuncCache;

bool validate_ufunc_locked(uintptr_t fn, u16& parmsSize, u16& retOff, u32& flags) {
    if (!fn || (fn & 7u) || !obj_valid_locked(fn)) return false;
    std::string cn;
    if (!obj_class_name_locked(fn, cn) || cn != "Function") return false;
    if (!read_u16(fn + 0xb6, parmsSize) || parmsSize > 512) return false;
    if (!read_u16(fn + 0xb8, retOff) || (retOff != 0xFFFFu && retOff > 512)) return false;
    if (!read_u32(fn + 0xb0, flags) || !(flags & 0x400u)) return false;  // FUNC_Native
    u64 thunk = 0;
    if (!read_u64(fn + 0xd8, thunk) || !thunk || !in_unreal_exec_locked(uintptr_t(thunk))) return false;
    return true;
}

void ufunc_chain_locked(uintptr_t cls, uintptr_t* out, int& n) {
    n = 0;
    if (!g_layout.valid) return;
    for (int d = 0; d < 64 && cls && n < 64; ++d) {
        if (!obj_valid_locked(cls)) break;
        out[n++] = cls;
        u64 sup = 0;
        if (!read_u64(cls + g_layout.superOff, sup) || !sup) break;
        cls = uintptr_t(sup);
    }
}

bool find_ufunction_locked(uintptr_t targetClass, const char* funcName, UFuncInfo& out) {
    out = UFuncInfo{};
    if (!g_objects.ok || !g_layout.valid || !targetClass || !funcName) return false;
    const std::string key = std::to_string(static_cast<unsigned long long>(targetClass)) + ":" + funcName;
    auto it = g_ufuncCache.find(key);
    if (it != g_ufuncCache.end()) {
        const UFuncInfo& c = it->second;
        if (c.fn) {
            u16 ps = 0, ro = 0;
            u32 fl = 0;
            if (validate_ufunc_locked(c.fn, ps, ro, fl)) {
                out = c;
                return true;
            }
            g_ufuncCache.erase(it);
        } else if (g_ticks.load() < c.nextRetryTick) {
            return false;
        } else {
            g_ufuncCache.erase(it);
        }
    }
    uintptr_t chain[64];
    int chainN = 0;
    ufunc_chain_locked(targetClass, chain, chainN);
    auto accept = [&](uintptr_t fn, uintptr_t owner) -> bool {
        u16 ps = 0, ro = 0;
        u32 fl = 0;
        if (!validate_ufunc_locked(fn, ps, ro, fl)) return false;
        UFuncInfo info;
        info.fn = fn;
        info.parmsSize = ps;
        info.retOff = ro;
        info.flags = fl;
        info.ownerClass = owner;
        g_ufuncCache[key] = info;
        out = info;
        return true;
    };
    // 1. Reflected UFunction children on the class or any superclass.
    for (int ci = 0; ci < chainN; ++ci) {
        const uintptr_t cls = chain[ci];
        u64 child = 0;
        if (!read_u64(cls + g_layout.childrenOff, child)) continue;
        uintptr_t field = uintptr_t(child);
        for (int guard = 0; field && guard < 8192; ++guard) {
            if ((field & 7u) || !readable_fast(field, 0x30)) break;
            std::string nm;
            if (obj_name_locked(field, nm) && nm == funcName) {
                if (accept(field, cls)) return true;
            }
            u64 next = 0;
            if (!read_u64(field + kUFieldNextOff, next)) break;
            field = uintptr_t(next);
        }
    }
    // 2. GObjects scan for a Function whose outer is one of the class chain.
    uintptr_t found = 0, foundOwner = 0;
    for_each_object_locked([&](uintptr_t obj) {
        if (found) return;
        std::string cn;
        if (!obj_class_name_locked(obj, cn) || cn != "Function") return;
        std::string nm;
        if (!obj_name_locked(obj, nm) || nm != funcName) return;
        u64 outer = 0;
        if (!read_u64(obj + kObjOuterOff, outer) || !outer) return;
        uintptr_t ownerCls = 0;
        for (int ci = 0; ci < chainN; ++ci) {
            if (chain[ci] == uintptr_t(outer)) {
                ownerCls = chain[ci];
                break;
            }
        }
        if (!ownerCls) {
            std::string on;
            if (!obj_name_locked(uintptr_t(outer), on)) return;
            for (int ci = 0; ci < chainN; ++ci) {
                std::string ccn;
                if (obj_name_locked(chain[ci], ccn) && ccn == on) {
                    ownerCls = chain[ci];
                    break;
                }
            }
        }
        if (!ownerCls) return;
        found = obj;
        foundOwner = ownerCls;
    });
    if (found && accept(found, foundOwner)) return true;
    UFuncInfo miss;
    miss.nextRetryTick = g_ticks.load() + 300u;
    g_ufuncCache[key] = miss;
    return false;
}

bool call_ufunction_locked(uintptr_t obj, const UFuncInfo& uf, void* parms, size_t parmsCap, const char* tag) {
    if (!obj || !uf.fn || !parms || parmsCap < size_t(uf.parmsSize)) return false;
    if (!obj_valid_locked(obj)) return false;
    u16 ps = 0, ro = 0;
    u32 fl = 0;
    if (!validate_ufunc_locked(uf.fn, ps, ro, fl)) {
        PV_SDK_LOG("pe: %s UFunction stale", tag ? tag : "?");
        return false;
    }
    if (!resolve_process_event_locked()) {
        PV_SDK_LOG("pe: %s unavailable (ProcessEvent unresolved)", tag ? tag : "?");
        return false;
    }
    using ProcessEventFn = void (*)(void*, void*, void*);
    ProcessEventFn fn = reinterpret_cast<ProcessEventFn>(g_processEvent.load(std::memory_order_acquire));
    fn(reinterpret_cast<void*>(obj), reinterpret_cast<void*>(uf.fn), parms);
    return true;
}

bool collect_ufunc_param_locked(uintptr_t fn, const char* want, i32& offset, std::string* typeOut) {
    offset = -1;
    if (!g_layout.valid) return false;
    u64 fp = 0;
    if (!read_u64(fn + g_layout.childPropsOff, fp) || !fp) return false;
    for (int guard = 0; fp && guard < 128; ++guard) {
        if ((fp & 7u) || !readable_fast(uintptr_t(fp), kFieldNameOff + 8)) break;
        std::string nm;
        if (!field_name_locked(uintptr_t(fp), nm)) break;
        if (nm == want) {
            if (!read_i32(uintptr_t(fp) + kPropOffsetOff, offset) || offset < 0) {
                offset = -1;
                return false;
            }
            if (typeOut) field_class_name_locked(uintptr_t(fp), *typeOut);
            return true;
        }
        u64 next = 0;
        if (!read_u64(uintptr_t(fp) + kFieldNextOff, next)) break;
        fp = next;
    }
    return false;
}

BoundFloat g_bWalk, g_bCrouch, g_bGravity, g_bAirControl, g_bGroundFriction, g_bBraking, g_bFov;
BoundFloat g_bAccel, g_bMaxFlySpeed, g_bBrakingFlying, g_bADSSpeed, g_bSprintAccel;
BoundFloat g_bHealth, g_bDamageMul, g_bSprintMul, g_bStepHeight, g_bInstantStop;
BoundFloat g_bSlowMul, g_bMaxSlow, g_bHitSlow;
BoundFloat g_bWalkableAngle, g_bWalkableZ, g_bFallingFriction, g_bBrakingFalling;
BoundInt g_bArmour, g_bHelmet, g_bCash, g_bRespawn;
BoundBool g_bInvul, g_bHealthDead, g_bApplyFallDamage, g_bGameNoFall, g_bCheatFlying;
BoundBool g_bCamClipProtect, g_bVRPawnCamClip, g_bOOBEnabled, g_bUnderPlaySpaceExploit, g_bVirtualStock;
BoundFloat g_bPlaySpaceKillDelay;
BoundFloat g_bVignetteMul, g_bVignetteIntensity, g_bVignetteTarget;
BoundFloat g_bSpawnProt, g_bFootstepInterval, g_bMinFootstepInterval;
BoundFloat g_bCrouchedHalfHeight, g_bAirControlBoost;
BoundFloat g_bFallDamage, g_bRespawnExtra;
BoundFloat g_bMaxHealth, g_bHeightOffset, g_bTeleportFade;
BoundFloat g_bJumpZ;
BoundInt g_bJumpMax;
BoundBool g_bRightHanded;
FieldInfo g_fVelocity, g_fTriggerRatio, g_fLeftTriggerRatio;
bool g_hasVelocity = false, g_hasTriggerRatio = false;
bool g_hasLeftTriggerRatio = false;
float g_armorRegenAcc = 0.f, g_helmetRegenAcc = 0.f;

// Extra local baseline-restored state for the v0.2.5 player and OP mods.
struct RootScaleState {
    uintptr_t comp = 0;
    uintptr_t compCls = 0;
    i32 offset = -1;
    bool captured = false;
    bool driven = false;
    double base[3] = {1.0, 1.0, 1.0};
};
RootScaleState g_rootScale;

struct PlaySpaceState {
    uintptr_t pawn = 0;
    uintptr_t pawnCls = 0;
    i32 offset = -1;
    bool captured = false;
    bool driven = false;
    double base[3] = {0.0, 0.0, 0.0};
};
PlaySpaceState g_playSpace;

// Per-target captured baselines for the OP enemy mods (One HP, Freeze, Enemy
// Gravity). Keyed by the tracked pawn pointer and pruned when a target stays
// out of scope, restoring the captured fields once before dropping the state.
struct EnemyTargetState {
    uintptr_t pawn = 0, healthComp = 0, moveComp = 0, rootComp = 0;
    uintptr_t healthCls = 0, moveCls = 0, rootCls = 0;
    i32 healthOff = -1, deadOff = -1;
    i32 walkOff = -1, crouchOff = -1, gravOff = -1, scaleOff = -1;
    bool moveResolved = false;
    bool hpCaptured = false, hpDriven = false;
    float baseHealth = 0.f;
    bool walkCaptured = false, walkDriven = false;
    float baseWalk = 0.f, baseCrouch = 0.f;
    bool gravCaptured = false, gravDriven = false;
    float baseGravity = 1.f;
    bool scaleCaptured = false, scaleDriven = false;
    double baseScale[3] = {1.0, 1.0, 1.0};
    i32 armorOff = -1, helmetOff = -1;
    bool armorResolved = false;
    bool armorCaptured = false, armorDriven = false;
    i32 baseArmor = 0, baseHelmet = 0;
    unsigned lastSeen = 0;
};
std::vector<EnemyTargetState> g_enemyStates;

void restore_root_scale_locked() {
    if (g_rootScale.driven && g_rootScale.offset >= 0 && same_object_class_locked(g_rootScale.comp, g_rootScale.compCls))
        write_mem_doubles(g_rootScale.comp + size_t(g_rootScale.offset), g_rootScale.base);
    g_rootScale = RootScaleState{};
}

void restore_playspace_locked() {
    if (g_playSpace.driven && g_playSpace.offset >= 0 && same_object_class_locked(g_playSpace.pawn, g_playSpace.pawnCls))
        write_mem_doubles(g_playSpace.pawn + size_t(g_playSpace.offset), g_playSpace.base);
    g_playSpace = PlaySpaceState{};
}

void restore_enemy_health_locked(EnemyTargetState& s) {
    if (s.hpDriven && s.healthOff >= 0 && same_object_class_locked(s.healthComp, s.healthCls)) {
        bool dead = false;
        if (s.deadOff >= 0) {
            u8 d = 0;
            if (read_val<u8>(s.healthComp + size_t(s.deadOff), d, false) && d) dead = true;
        }
        if (!dead) write_f32(s.healthComp + size_t(s.healthOff), s.baseHealth);
    }
    s.hpDriven = s.hpCaptured = false;
}

void restore_enemy_walk_locked(EnemyTargetState& s) {
    if (s.walkDriven && same_object_class_locked(s.moveComp, s.moveCls)) {
        if (s.walkOff >= 0) write_f32(s.moveComp + size_t(s.walkOff), s.baseWalk);
        if (s.crouchOff >= 0) write_f32(s.moveComp + size_t(s.crouchOff), s.baseCrouch);
    }
    s.walkDriven = s.walkCaptured = false;
}

void restore_enemy_grav_locked(EnemyTargetState& s) {
    if (s.gravDriven && s.gravOff >= 0 && same_object_class_locked(s.moveComp, s.moveCls))
        write_f32(s.moveComp + size_t(s.gravOff), s.baseGravity);
    s.gravDriven = s.gravCaptured = false;
}

void restore_enemy_scale_locked(EnemyTargetState& s) {
    if (s.scaleDriven && s.scaleOff >= 0 && same_object_class_locked(s.rootComp, s.rootCls))
        write_mem_doubles(s.rootComp + size_t(s.scaleOff), s.baseScale);
    s.scaleDriven = s.scaleCaptured = false;
}

void restore_enemy_armor_locked(EnemyTargetState& s) {
    if (s.armorDriven && obj_valid_locked(s.pawn)) {
        if (s.armorOff >= 0) write_i32(s.pawn + size_t(s.armorOff), s.baseArmor);
        if (s.helmetOff >= 0) write_i32(s.pawn + size_t(s.helmetOff), s.baseHelmet);
    }
    s.armorDriven = s.armorCaptured = false;
}

void restore_enemy_state_locked(EnemyTargetState& s) {
    restore_enemy_health_locked(s);
    restore_enemy_walk_locked(s);
    restore_enemy_grav_locked(s);
    restore_enemy_scale_locked(s);
    restore_enemy_armor_locked(s);
}

void restore_enemy_states_locked() {
    for (auto& s : g_enemyStates) restore_enemy_state_locked(s);
    g_enemyStates.clear();
}


// Overlay-owned controller sample used by Fly Mode. Updated before pvsdk::tick
// from the OpenXR overlay so flight never consumes trigger input (leaving both
// triggers free for shooting) and is suppressed while the menu is open.
struct ControllerSample {
    float lx = 0.f, ly = 0.f, rx = 0.f, ry = 0.f;
    bool menuOpen = false;
};
ControllerSample g_pad;

// Active MOVE_Flying state. Mode/custom-mode bytes are saved at activation and
// restored exactly when Fly Mode is toggled off or the local pawn changes.
struct FlyRuntime {
    bool active = false;
    uintptr_t comp = 0;
    uintptr_t compCls = 0;
    bool hasMode = false, hasCustom = false;
    i32 modeOff = -1, customOff = -1;
    u8 savedMode = 0, savedCustom = 0;
    unsigned nextModeRetryTick = 0;
};
FlyRuntime g_fly;
constexpr u8 kMoveModeFlying = 5;
std::vector<EspTarget> g_espTargets;
double g_camT[3] = {0, 0, 0};
double g_camQ[4] = {0, 0, 0, 1};
bool g_camValid = false;

// Compact view of the avatar's own reference skeleton (USkeletalMesh
// RefSkeleton: RawRefBoneInfo @ +0x2e8 with 12-byte FMeshBoneInfo entries and
// RawRefBonePose @ +0x2f8 with 0x60-byte FTransforms in this UE 5.1 build).
struct RefSkeletonCache {
    uintptr_t skm = 0;
    int refBoneCount = 0;
    int boneCount = 0;
    int keyRefIdx[kEspMaxBones];
    signed char keyParent[kEspMaxBones];
    int headKey = -1, neckKey = -1, chestKey = -1, pelvisKey = -1;
    int handKey[2] = {-1, -1};
    int footKey[2] = {-1, -1};
    std::vector<i32> refParent;  // reference-skeleton parent index per bone, for FK fallback
    RefSkeletonCache() {
        for (int i = 0; i < kEspMaxBones; ++i) {
            keyRefIdx[i] = -1;
            keyParent[i] = -1;
        }
    }
};

// Cached player/pawn targets shared by ESP and aim assistance. Refreshing the
// actor list is throttled; world-space head/feet/skeleton points are refreshed
// every tick and projected by the OpenXR overlay with the live eye views.
struct AimActor {
    uintptr_t actor = 0;
    uintptr_t cls = 0;
    uintptr_t root = 0;
    uintptr_t head = 0;
    uintptr_t ps = 0;
    uintptr_t healthComp = 0;
    uintptr_t moveComp = 0;
    uintptr_t teamObj = 0;
    uintptr_t avatarComp = 0;
    uintptr_t rootCls = 0;
    uintptr_t headCls = 0;
    uintptr_t healthCls = 0;
    uintptr_t moveCls = 0;
    uintptr_t teamCls = 0;
    uintptr_t avatarCls = 0;
    uintptr_t skm = 0;
    i32 healthOff = -1;
    i32 maxHealthOff = -1;
    i32 teamOff = -1;
    i32 deadOff = -1;
    i32 walkOff = -1;
    i32 crouchOff = -1;
    i32 gravOff = -1;
    i32 cachedCompOff = -1;
    i32 boundsOff = -1;
    i32 boundsWorldFlagOff = -1;
    u8 boundsWorldByteOff = 0;
    u8 boundsWorldMask = 0;
    RefSkeletonCache skel;
    bool hasSkel = false;
    bool hasPrev = false;
    double prevHead[3] = {0, 0, 0};
    double vel[3] = {0, 0, 0};
    double lastTick = 0.0;
    std::string name;
};

struct AimPoint {
    double pos[3] = {0, 0, 0};
    double pts[4][3] = {};  // 0 head, 1 neck, 2 chest, 3 pelvis
    float angles[4] = {180.f, 180.f, 180.f, 180.f};  // angle from view forward per bone
    double vel[3] = {0, 0, 0};
    float distance = 0.f;
    float health = 0.f;
    bool enemy = true;
    bool dead = false;
    uintptr_t actor = 0;
    // Live health binding, re-read when aiming so a target that died after the
    // last ESP scan is never selected while its corpse is still in the list.
    uintptr_t healthComp = 0;
    uintptr_t healthCls = 0;
    i32 healthOff = -1;
    i32 maxHealthOff = -1;
    i32 deadOff = -1;
};

std::vector<AimActor> g_aimActors;
std::unordered_set<uintptr_t> g_aimActorPtrs;
std::unordered_map<uintptr_t, int> g_actorClassFilter;
i32 g_aimSweepCursor = 0;
std::vector<AimPoint> g_aimPoints;
unsigned g_nextAimScanTick = 0;
uintptr_t g_heldItem = 0;
uintptr_t g_heldGun = 0;

// Cached local-team lookup (avoids walking Pawn/PlayerState property lists on
// every ESP/aim refresh). Offsets are re-resolved when the pawn/state change.
struct LocalTeamCache {
    uintptr_t pawn = 0;
    uintptr_t ps = 0;
    i32 pawnOff = -1;
    i32 psOff = -1;
};
LocalTeamCache g_localTeam;

struct CachedBullet {
    uintptr_t obj = 0;
    uintptr_t cls = 0;
    float baseDamage = 0.f;
    float baseImpact = 0.f;
    float baseMaxLife = 0.f;
    float baseSpeed = 0.f;
    float baseGravity = 0.f;
    float baseVehicle = 0.f;
    float basePenetration = 0.f;
    float baseEffectScale = 1.f;
    bool baseShouldSlow = false;
    bool damageCaptured = false;
    bool impactCaptured = false;
    bool speedCaptured = false;
    bool maxLifeCaptured = false;
    bool gravityCaptured = false;
    bool vehicleCaptured = false;
    bool penetrationCaptured = false;
    bool effectCaptured = false;
    bool slowCaptured = false;
    bool speedDriven = false;
    bool impactDriven = false;
    bool lifeDriven = false;
    bool gravityDriven = false;
    bool vehicleDriven = false;
    bool penetrationDriven = false;
    bool effectDriven = false;
    bool slowDriven = false;
    // Per-tick memo of the expensive local-ownership check.
    unsigned localMemoTick = 0;
    u8 localMemo = 0;
};
std::vector<CachedBullet> g_bulletCache;
i32 g_bulletSweepCursor = 0;
unsigned g_nextBulletScanTick = 0;
int g_bulletSeen = 0, g_bulletOwned = 0, g_bulletAimed = 0;
std::string g_bulletGunCls, g_bulletShooterCls, g_bulletLocalShooterCls;
// Fire-time aim override (updated by the Frida hook on the authoritative
// PavlovPlayerController bullet-spawn path when it is installed).
int g_fireCalls = 0, g_fireLocal = 0, g_fireApplied = 0, g_fireNoTarget = 0;
bool g_fireHookReady = false;

// Persistent cache: class pointer -> is-a VRGun. Used by the held-weapon scan
// and spawn verification instead of rebuilding a map for every GObjects walk.
std::unordered_map<uintptr_t, u8> g_gunClsKindCache;
bool gun_class_is_gun_locked(uintptr_t cls) {
    if (!cls) return false;
    auto it = g_gunClsKindCache.find(cls);
    if (it != g_gunClsKindCache.end()) return it->second != 0;
    const bool isGun = class_is_a_locked(cls, "VRGun");
    if (g_gunClsKindCache.size() < 32768) g_gunClsKindCache.emplace(cls, isGun ? 1 : 0);
    return isGun;
}

// Game mode instance (resolved lazily when spawning a vehicle in a round).
uintptr_t g_gameMode = 0;

// Last known loaded magazine capacity; used as an ammo refill fallback when a
// magazine is detached (gun.Magazine temporarily null) mid-reload.
i32 g_lastMagCapacity = 0;
unsigned g_heldGunMissTick = 0;

// Name Spoofer / Hider state: rewrites the local PavlovPlayerState
// PlayerNamePrivate FString (TArray<TCHAR>, 2-byte UTF-16 on this build) in
// place and restores the original characters when disabled or on respawn.
struct NameSpoofState {
    uintptr_t ps = 0;
    uintptr_t psCls = 0;
    i32 offset = -1;
    bool captured = false;
    bool applied = false;
    std::vector<u16> original;  // includes trailing NUL when present
    int appliedCycle = -1;
};
NameSpoofState g_nameSpoof;

bool read_fstring_utf16_locked(uintptr_t addr, std::vector<u16>& out, i32& numOut, i32& maxOut) {
    out.clear();
    numOut = maxOut = 0;
    u64 data = 0;
    i32 num = 0, max = 0;
    if (!read_u64(addr, data) || !read_i32(addr + 8, num) || !read_i32(addr + 12, max)) return false;
    if (!data || num <= 0 || num > 1024 || max < num || max > 4096) return false;
    const uintptr_t p = uintptr_t(data);
    if (!readable_fast(p, size_t(num) * 2)) return false;
    out.resize(size_t(num));
    for (i32 i = 0; i < num; ++i) {
        u16 ch = 0;
        if (!read_u16(p + size_t(i) * 2, ch)) {
            out.clear();
            return false;
        }
        out[size_t(i)] = ch;
    }
    numOut = num;
    maxOut = max;
    return true;
}

bool write_fstring_utf16_capacity_locked(uintptr_t addr, const u16* text, size_t chars, bool requireFullFit) {
    u64 data = 0;
    i32 num = 0, max = 0;
    if (!read_u64(addr, data) || !read_i32(addr + 8, num) || !read_i32(addr + 12, max)) return false;
    if (!data || max <= 0 || max > 4096) return false;
    const size_t need = chars + 1;
    if (requireFullFit && need > size_t(max)) return false;
    const size_t fit = std::min<size_t>(chars, size_t(max) - 1);
    const uintptr_t p = uintptr_t(data);
    if (!range_contains(g_maps.writable, p, size_t(fit + 1) * 2)) return false;
    for (size_t i = 0; i < fit; ++i) {
        if (!write_u16(p + i * 2, text[i])) return false;
    }
    if (!write_u16(p + fit * 2, 0)) return false;
    return write_i32(addr + 8, i32(fit + 1));
}

void restore_name_spoof_locked() {
    if (g_nameSpoof.applied && g_nameSpoof.ps && g_nameSpoof.offset >= 0 &&
        same_object_class_locked(g_nameSpoof.ps, g_nameSpoof.psCls) && !g_nameSpoof.original.empty()) {
        const size_t n = g_nameSpoof.original.size();
        const size_t chars = (n > 0 && g_nameSpoof.original[n - 1] == 0) ? n - 1 : n;
        write_fstring_utf16_capacity_locked(g_nameSpoof.ps + size_t(g_nameSpoof.offset), g_nameSpoof.original.data(),
                                            chars, false);
    }
    g_nameSpoof = NameSpoofState{};
}

const ModState* state_locked(const char* id);

const u16* name_spoof_text_locked(int cycle, size_t& len) {
    static const u16 kHidden[] = {0x200B, 0x200B, 0x200B};
    static const u16 kGuest[] = {'G', 'u', 'e', 's', 't'};
    static const u16 kPlayer[] = {'P', 'l', 'a', 'y', 'e', 'r'};
    static const u16 kBot[] = {'B', 'o', 't'};
    switch (cycle) {
        case 1: len = 3; return kHidden;
        case 2: len = 5; return kGuest;
        case 3: len = 6; return kPlayer;
        case 4: len = 3; return kBot;
        default: len = 0; return nullptr;
    }
}

void apply_name_spoof_locked() {
    const ModState* s = state_locked("player_namespoof");
    const int cycle = s ? std::clamp(s->cycle, 0, 4) : 0;
    if (cycle == 0) {
        if (g_nameSpoof.applied || g_nameSpoof.captured) restore_name_spoof_locked();
        return;
    }
    if (!g_localPs || !obj_valid_locked(g_localPs)) {
        if (g_nameSpoof.applied) restore_name_spoof_locked();
        return;
    }
    const uintptr_t psCls = obj_class_locked(g_localPs);
    FieldInfo fi;
    if (!find_property_locked(psCls, "PlayerNamePrivate", fi) || fi.offset < 0) {
        if (g_nameSpoof.applied) restore_name_spoof_locked();
        return;
    }
    if (g_nameSpoof.ps != g_localPs || g_nameSpoof.psCls != psCls || g_nameSpoof.offset != fi.offset) {
        if (g_nameSpoof.applied) restore_name_spoof_locked();
        g_nameSpoof = NameSpoofState{};
        std::vector<u16> orig;
        i32 num = 0, max = 0;
        if (read_fstring_utf16_locked(g_localPs + size_t(fi.offset), orig, num, max) && !orig.empty()) {
            g_nameSpoof.ps = g_localPs;
            g_nameSpoof.psCls = psCls;
            g_nameSpoof.offset = fi.offset;
            g_nameSpoof.original = std::move(orig);
            g_nameSpoof.captured = true;
        } else {
            return;
        }
    }
    if (!g_nameSpoof.captured) return;
    size_t len = 0;
    const u16* text = name_spoof_text_locked(cycle, len);
    if (!text) return;
    const uintptr_t addr = g_nameSpoof.ps + size_t(g_nameSpoof.offset);
    u64 data = 0;
    i32 num = 0, max = 0;
    if (!read_u64(addr, data) || !read_i32(addr + 8, num) || !read_i32(addr + 12, max)) return;
    if (i32(len + 1) > max) {
        static unsigned lastWarnTick = 0;
        if (g_ticks.load() - lastWarnTick > 600u) {
            lastWarnTick = g_ticks.load();
            PV_SDK_LOG("namespoof: capacity too small need=%zu max=%d", len + 1, max);
        }
        return;
    }
    if (!write_fstring_utf16_capacity_locked(addr, text, len, true)) return;
    g_nameSpoof.applied = true;
    g_nameSpoof.appliedCycle = cycle;
}

// Projectile reflection caches (declared early so clear_local_locked() can
// drop stale class/offset entries on respawn or level change).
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
    i32 effectScaleOff = -1;
    i32 slowOff = -1;
    i32 gunClassOff = -1;
    i32 rootOff = -1;
};
std::unordered_map<uintptr_t, BulletClassInfo> g_bulletClassCache;
std::unordered_map<uintptr_t, i32> g_projVelOffCache;
std::unordered_map<uintptr_t, i32> g_projGravityOffCache;

void restore_gun_baseline_locked();

// Pending spawner actions are queued by the menu overlay thread and executed
// only by the game-thread pump (Frida hook on the ProcessEvent wrapper), so
// native spawning/give calls and OP actions never run concurrently with the
// game thread. If the pump hook is unavailable, tick() logs the skipped
// requests and expires them instead of executing them off-thread.
enum PendingSpawnKind : u8 {
    kPendingGun = 1,
    kPendingVehicle = 2,
    kPendingKillAll = 3,
    kPendingInstantPlant = 4,
    kPendingPlantAnywhere = 5,
    kPendingDefuse = 6,
    kPendingDetonate = 7,
    kPendingGiveBomb = 8,
    kPendingRefillAmmo = 9,
    kPendingKillNearest = 10,
    kPendingCoverage = 11,
    kPendingDumpPlayers = 12,
    kPendingRebind = 13,
    kPendingDumpHeld = 14,
};
struct PendingSpawn {
    u8 kind = 0;
    int option = 0;
    unsigned queuedTick = 0;
};
std::vector<PendingSpawn> g_pendingSpawns;
std::atomic<unsigned> g_pendingSpawnCount{0};
std::atomic<unsigned> g_pumpCalls{0};
unsigned g_lastPumpTick = 0;
bool g_pumpSkipLogged = false;
int drain_pending_spawns_locked();
void action_refill_ammo_now_locked();
void action_kill_nearest_locked();
void action_log_coverage_locked();
void action_dump_players_locked();
void action_rebind_local_locked();
void action_dump_held_locked();
void rebuild_report_locked();

// ---------------------------------------------------------------------------
// Spawner helpers (weapons + vehicles) via ProcessEvent
// ---------------------------------------------------------------------------
bool read_component_transform_scale_locked(uintptr_t comp, double t[3], double q[4], double sc[3]);
bool read_component_transform_locked(uintptr_t comp, double t[3], double q[4]);
void quat_rotate(const double q[4], const double v[3], double out[3]);

bool str_ieq(const std::string& a, const char* b) {
    if (!b) return false;
    size_t i = 0;
    for (; i < a.size() && b[i]; ++i) {
        const unsigned char ca = static_cast<unsigned char>(a[i]);
        const unsigned char cb = static_cast<unsigned char>(b[i]);
        if (std::tolower(ca) != std::tolower(cb)) return false;
    }
    return i == a.size() && b[i] == '\0';
}

// Lowercase alphanumeric normalization used for tolerant Name/ID matching
// ("T-34" -> "t34", "Panzer IV" -> "panzeriv", "Willys Jeep" -> "willysjeep").
std::string norm_key_locked(const std::string& s) {
    std::string o;
    o.reserve(s.size());
    for (unsigned char ch : s) {
        if (std::isalnum(ch)) o.push_back(char(std::tolower(ch)));
    }
    return o;
}

// Raw 8-byte FName copied straight from a reflected TArray/TMap used as a
// UFunction NameProperty argument (no FName-pool construction required).
bool read_raw_name_prop_locked(uintptr_t addr, u64& raw, std::string& out) {
    raw = 0;
    out.clear();
    u32 comp = 0, num = 0;
    if (!read_u32(addr, comp) || !read_u32(addr + 4, num)) return false;
    if (comp == 0 && num == 0) return false;
    std::string nm;
    if (!decode_fname_value_locked(comp, num, nm) || nm.empty()) return false;
    if (read_u64(addr, raw) && raw) {
        out = std::move(nm);
        return true;
    }
    // Fallback: rebuild the 8-byte FName from its validated parts.
    raw = (u64(num) << 32) | u64(comp);
    out = std::move(nm);
    return raw != 0;
}

bool read_array_prop_locked(uintptr_t obj, const char* propName, i32 fallbackOffset, u64& data, i32& num,
                            i32& max) {
    data = 0;
    num = max = 0;
    if (!obj || !obj_valid_locked(obj)) return false;
    i32 off = -1;
    FieldInfo fi;
    if (find_property_locked(obj_class_locked(obj), propName, fi) && fi.className == "ArrayProperty" &&
        fi.offset >= 0)
        off = fi.offset;
    else if (fallbackOffset >= 0)
        off = fallbackOffset;
    if (off < 0) return false;
    const uintptr_t a = obj + size_t(off);
    if (!read_u64(a, data) || !read_i32(a + 8, num) || !read_i32(a + 12, max)) return false;
    if (num < 0 || num > 16384 || max < 0 || max > 262144) return false;
    return true;
}

bool gun_owned_by_local_locked(uintptr_t gun) {
    if (!gun || !obj_valid_locked(gun)) return false;
    for (uintptr_t ctrl : {g_rightCtrl, g_leftCtrl}) {
        if (!ctrl || !obj_valid_locked(ctrl)) continue;
        for (const char* p : {"Pickup", "Grabbed"}) {
            uintptr_t it = 0;
            if (!read_object_property_locked(ctrl, p, it) || !it) continue;
            if (it == gun) return true;
            uintptr_t g = 0;
            if (read_object_property_locked(it, "Gun", g) && g == gun) return true;
        }
    }
    for (const char* p : {"Controller", "LastReceviedController", "Owner", "Instigator", "Parent"}) {
        uintptr_t v = 0;
        if (read_object_property_locked(gun, p, v) &&
            (v == g_localPawn || v == g_localPc || v == g_rightCtrl || v == g_leftCtrl))
            return true;
    }
    uintptr_t cur = gun;
    for (int d = 0; d < 5; ++d) {
        u64 outer = 0;
        if (!read_u64(cur + kObjOuterOff, outer) || !outer) break;
        cur = uintptr_t(outer);
        if (cur == g_localPawn || cur == g_localPc || cur == g_rightCtrl || cur == g_leftCtrl) return true;
    }
    return false;
}

int count_local_guns_locked() {
    int n = 0;
    if (!g_objects.ok || !g_layout.valid) return 0;
    for_each_object_locked([&](uintptr_t obj) {
        if (!obj_valid_locked(obj)) return;
        const uintptr_t cls = obj_class_locked(obj);
        if (!gun_class_is_gun_locked(cls)) return;
        std::string on;
        if (obj_name_locked(obj, on) && on.rfind("Default__", 0) == 0) return;
        if (gun_owned_by_local_locked(obj)) ++n;
    });
    return n;
}

const char* const kGunSpawnIds[] = {
        "ak",    "ak12",       "ak47",        "vanas",  "aug",     "awp",        "m16",      "ar9",
        "smg",   "mp5",        "p90",         "uzi",    "de",      "m9",         "1911",     "revolver",
        "shotgun", "sawedoff", "autoshotgun", "drumshotgun", "trenchgun", "sks", "kar98", "thompson",
        "taser", "crowbar",    "Knife"};
constexpr int kGunSpawnOptionCount = int(sizeof(kGunSpawnIds) / sizeof(kGunSpawnIds[0]));

const char* const kVehicleSpawnIds[] = {"panzer",  "sherman", "t34",   "tiger",      "ATV",
                                        "Truck",   "kubel",   "Willys", "willys_svt", "motorcycle"};
constexpr int kVehicleSpawnOptionCount = int(sizeof(kVehicleSpawnIds) / sizeof(kVehicleSpawnIds[0]));

uintptr_t g_staticsCdo = 0;
std::unordered_map<uintptr_t, u8> g_actionClassCache;
int team_mode_locked();
int actor_role_locked(uintptr_t actor);

bool execute_gun_spawn_locked(int option) {
    if (!g_localPawn || !obj_valid_locked(g_localPawn)) {
        PV_SDK_LOG("gungive: local pawn not available yet");
        return false;
    }
    if (!g_localPc || !obj_valid_locked(g_localPc)) {
        PV_SDK_LOG("gungive: local player controller not available");
        return false;
    }
    if (!g_gameState || !obj_valid_locked(g_gameState)) {
        PV_SDK_LOG("gungive: PavlovGameState unavailable");
        return false;
    }
    const int sel = option >= 0 && option < kGunSpawnOptionCount ? option : 0;
    const char* want = kGunSpawnIds[sel];

    u64 arrData = 0;
    i32 arrNum = 0, arrMax = 0;
    if (!read_array_prop_locked(g_gameState, "SpawnableEquipment", 0x6d0, arrData, arrNum, arrMax) || !arrData ||
        arrNum <= 0) {
        PV_SDK_LOG("gungive: SpawnableEquipment unavailable (num=%d)", arrNum);
        return false;
    }
    const int total = std::min<i32>(arrNum, 4096);
    u64 raw = 0;
    std::string matched;
    for (int i = 0; i < total; ++i) {
        u64 r = 0;
        std::string nm;
        if (!read_raw_name_prop_locked(uintptr_t(arrData) + size_t(i) * 8, r, nm)) continue;
        if (str_ieq(nm, want)) {
            raw = r;
            matched = nm;
            break;
        }
    }
    if (!raw) {
        const std::string wantNorm = norm_key_locked(want);
        for (int i = 0; i < total && !wantNorm.empty(); ++i) {
            u64 r = 0;
            std::string nm;
            if (!read_raw_name_prop_locked(uintptr_t(arrData) + size_t(i) * 8, r, nm)) continue;
            if (norm_key_locked(nm) == wantNorm) {
                raw = r;
                matched = nm;
                break;
            }
        }
    }
    if (!raw) {
        PV_SDK_LOG("gungive: '%s' not found in SpawnableEquipment (%d entries)", want, total);
        return false;
    }

    int before = count_local_guns_locked();
    auto put_param = [](u8* buf, size_t cap, i32 off, const void* src, size_t len) {
        if (off < 0 || size_t(off) + len > cap) return false;
        std::memcpy(buf + off, src, len);
        return true;
    };
    auto param_off = [](const UFuncInfo& uf, const char* name, i32 size) -> i32 {
        i32 off = -1;
        std::string ty;
        if (collect_ufunc_param_locked(uf.fn, name, off, &ty) && off >= 0 && off + size <= i32(uf.parmsSize) &&
            off + size <= 64)
            return off;
        return -1;
    };

    // Only the local PavlovPawn.Give path is used. ServerGive, Buy and
    // ServerBuy are never invoked from the client: ServerGive/ServerBuy are
    // NetServer RPCs whose ProcessEvent calls disconnect online clients, and
    // Buy is deprecated. Give(EquipmentName, Skin, bWithAmmo=true,
    // bByBuyMenu=false) builds the weapon in local inventory without any RPC.
    UFuncInfo uf;
    if (!find_ufunction_locked(obj_class_locked(g_localPawn), "Give", uf)) {
        PV_SDK_LOG("gungive: PavlovPawn.Give UFunction unavailable on local pawn");
        return false;
    }
    if (uf.parmsSize > 64) {
        PV_SDK_LOG("gungive: PavlovPawn.Give parms size %u unexpected; aborting", unsigned(uf.parmsSize));
        return false;
    }
    if (uf.flags & (0x00000040u | 0x00000080u)) {  // FUNC_Net / FUNC_NetReliable
        PV_SDK_LOG("gungive: PavlovPawn.Give carries Net RPC flags (0x%x); refusing to avoid a server RPC", uf.flags);
        return false;
    }
    alignas(16) u8 p[64] = {};
    const i32 eq = param_off(uf, "EquipmentName", 8);
    const i32 skin = param_off(uf, "Skin", 8);
    const i32 ammo = param_off(uf, "bWithAmmo", 1);
    const i32 buy = param_off(uf, "bByBuyMenu", 1);
    if (eq < 0 || skin < 0 || ammo < 0 || buy < 0) {
        PV_SDK_LOG("gungive: PavlovPawn.Give parameters unresolved (EquipmentName=%d Skin=%d bWithAmmo=%d bByBuyMenu=%d)",
                   eq, skin, ammo, buy);
        return false;
    }
    if (!put_param(p, sizeof(p), eq, &raw, sizeof(raw))) {
        PV_SDK_LOG("gungive: PavlovPawn.Give EquipmentName parameter not resolved");
        return false;
    }
    if (skin != eq) p[skin] = 0;
    p[ammo] = 1;
    p[buy] = 0;
    const int role = actor_role_locked(g_localPawn);
    const bool dispatched = call_ufunction_locked(g_localPawn, uf, p, sizeof(p), "pawn.give");
    const int after = count_local_guns_locked();
    if (!dispatched) {
        PV_SDK_LOG("gungive: PavlovPawn.Give dispatch failed for %s (%s); local guns %d->%d", matched.c_str(), want,
                   before, after);
        return false;
    }
    PV_SDK_LOG("gungive: PavlovPawn.Give(%s, %s) dispatched (no NetServer RPC) role=%d%s; local guns %d->%d%s",
               matched.c_str(), want, role, role == 3 ? "" : " (host/offline only)", before, after,
               after > before ? "" : " (count unchanged)");
    return true;
}

bool game_mode_obj_valid_locked(uintptr_t obj) {
    if (!obj || !obj_valid_locked(obj)) return false;
    std::string on;
    if (obj_name_locked(obj, on) && on.rfind("Default__", 0) == 0) return false;
    return is_a_locked(obj, "PavlovGameMode");
}

// Live round game modes are Blueprint subclasses (BaseGameMode_C,
// PushGamemode_C, TTTv2GameMode_C, TheHiddenGameMode_C, PropHuntGameMode_C,
// LobbyMiniGame_C, WW2LobbyMiniGame_C, PavlovCustomGameMode, ...), so the old
// class-name prefix check rejected every real round mode and the vehicle
// spawner silently no-op'd. Resolve through GameState.AuthorityGameMode first
// and fall back to a superclass-chain scan using is_a(PavlovGameMode).
uintptr_t resolve_game_mode_locked() {
    if (g_gameMode && game_mode_obj_valid_locked(g_gameMode)) return g_gameMode;
    g_gameMode = 0;

    // Fast path: the GameState points straight at the live authority mode.
    if (g_gameState && obj_valid_locked(g_gameState)) {
        uintptr_t gm = 0;
        if (read_object_property_locked(g_gameState, "AuthorityGameMode", gm) && game_mode_obj_valid_locked(gm)) {
            g_gameMode = gm;
            std::string cn, on;
            obj_class_name_locked(gm, cn);
            obj_name_locked(gm, on);
            PV_SDK_LOG("gamemode: resolved via GameState.AuthorityGameMode -> %s (%s)", on.c_str(), cn.c_str());
            return g_gameMode;
        }
    }
    if (!g_objects.ok || !g_layout.valid) return 0;

    // Fallback: scan live instances whose class chain contains PavlovGameMode.
    std::unordered_map<uintptr_t, bool> clsCache;
    uintptr_t best = 0;
    for_each_object_locked([&](uintptr_t obj) {
        if (best) return;
        if (!obj_valid_locked(obj)) return;
        const uintptr_t cls = obj_class_locked(obj);
        auto it = clsCache.find(cls);
        bool isGm = false;
        if (it != clsCache.end()) {
            isGm = it->second;
        } else {
            isGm = class_is_a_locked(cls, "PavlovGameMode");
            clsCache.emplace(cls, isGm);
        }
        if (!isGm) return;
        std::string on;
        if (obj_name_locked(obj, on) && on.rfind("Default__", 0) == 0) return;
        best = obj;
    });
    if (best) {
        g_gameMode = best;
        std::string cn, on;
        obj_class_name_locked(best, cn);
        obj_name_locked(best, on);
        PV_SDK_LOG("gamemode: resolved via live scan -> %s (%s)", on.c_str(), cn.c_str());
    }
    return g_gameMode;
}

// Normalized alias score for VehicleInfoMap keys. The live map keys are
// display names such as "Panzer IV", "Willys Jeep", "Willys (Soviet)" or
// "Kubelwagen" rather than the short option IDs, so plain case-insensitive
// matching missed every row. Higher score wins; exact case-insensitive match
// is handled by the caller (1000).
int vehicle_key_score_locked(int sel, const std::string& key) {
    const std::string k = norm_key_locked(key);
    if (k.empty()) return 0;
    auto has = [&](const char* t) { return k.find(t) != std::string::npos; };
    const bool soviet = has("soviet") || has("svt") || has("russian") || has("ussr") || has("redarmy") || has("lend");
    switch (sel) {
        case 0:  // Panzer IV
            return has("panzer") ? (k == "panzeriv" ? 900 : 600) : ((has("pz4") || has("pzkpfw")) ? 400 : 0);
        case 1:  // Sherman
            return has("sherman") ? 600 : ((k == "m4" || k == "m4a1") ? 300 : 0);
        case 2:  // T-34
            return has("t34") ? (k == "t34" ? 900 : 600) : 0;
        case 3:  // Tiger
            return has("tiger") ? 600 : 0;
        case 4:  // ATV
            return (has("atv") || has("quad")) ? 600 : 0;
        case 5:  // Truck
            return has("truck") ? 600 : 0;
        case 6:  // Kubelwagen
            return has("kubel") ? 700 : 0;
        case 7:  // Willys Jeep
            if (has("willys") && !soviet) return k == "willysjeep" ? 900 : 650;
            return (!soviet && has("jeep")) ? 350 : 0;
        case 8:  // Willys (Soviet)
            if (has("willys") && soviet)
                return (k == "willyssoviet" || k == "willyssvt" || has("svt")) ? 950 : 700;
            return (soviet && (has("svt") || has("jeep"))) ? 300 : 0;
        case 9:  // Motorcycle
            return (has("motorcycle") || has("motorbike") || has("bike")) ? 600 : 0;
        default:
            return 0;
    }
}

bool execute_vehicle_spawn_locked(int option) {
    if (!g_gameState || !obj_valid_locked(g_gameState)) {
        PV_SDK_LOG("vehicle: PavlovGameState unavailable (not in a round)");
        return false;
    }
    const int sel = option >= 0 && option < kVehicleSpawnOptionCount ? option : 0;
    const char* want = kVehicleSpawnIds[sel];

    // Vehicle FNames are copied from the live PavlovGameState.VehicleInfoMap
    // keys (TMap, stride 0x48; raw FName at element+0) so the exact spelling
    // and FName number expected by SpawnVehicle* are preserved.
    u64 mapData = 0;
    i32 mapNum = 0, mapMax = 0;
    if (!read_array_prop_locked(g_gameState, "VehicleInfoMap", 0x6e0, mapData, mapNum, mapMax) || !mapData ||
        mapNum <= 0) {
        PV_SDK_LOG("vehicle: VehicleInfoMap unavailable (not in a vehicle-capable round)");
        return false;
    }
    const int total = std::min<i32>(mapNum, 1024);
    u64 raw = 0;
    std::string matched;
    int bestScore = 0;
    std::string keys;
    for (int i = 0; i < total; ++i) {
        u64 r = 0;
        std::string nm;
        if (!read_raw_name_prop_locked(uintptr_t(mapData) + size_t(i) * 0x48, r, nm)) continue;
        if (keys.size() < 240) {
            if (!keys.empty()) keys += ", ";
            keys += nm;
        }
        const int score = str_ieq(nm, want) ? 1000 : vehicle_key_score_locked(sel, nm);
        if (score > bestScore) {
            bestScore = score;
            raw = r;
            matched = nm;
            if (score >= 1000) break;
        }
    }
    if (!raw) {
        PV_SDK_LOG("vehicle: '%s' not found in VehicleInfoMap (%d rows: %s)", want, total, keys.c_str());
        return false;
    }
    PV_SDK_LOG("vehicle: matched option '%s' -> VehicleInfoMap key '%s' (score=%d)", want, matched.c_str(),
               bestScore);

    // Build an FTransform (quat@0, translation@0x20, scale@0x40; stride 0x60)
    // 2.5 m in front of the local pawn, raised slightly.
    u8 xform[96] = {};
    bool haveXform = false;
    {
        double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1}, sc[3] = {1, 1, 1};
        uintptr_t ref = g_rootComp && obj_valid_locked(g_rootComp) ? g_rootComp
                         : (g_headCam && obj_valid_locked(g_headCam) ? g_headCam : 0);
        if (ref && read_component_transform_scale_locked(ref, t, q, sc)) {
            const double fwdLocal[3] = {1, 0, 0};
            double fwd[3] = {1, 0, 0};
            quat_rotate(q, fwdLocal, fwd);
            double st[3] = {t[0] + fwd[0] * 250.0, t[1] + fwd[1] * 250.0, t[2] + fwd[2] * 250.0 + 30.0};
            double scl[3] = {1.0, 1.0, 1.0};
            std::memcpy(xform, q, 32);
            std::memcpy(xform + 0x20, st, 24);
            std::memcpy(xform + 0x40, scl, 24);
            haveXform = true;
        }
    }

    // Primary: PavlovGameMode.SpawnVehicleForPawn(localPawn, Vehicle)
    uintptr_t gm = resolve_game_mode_locked();
    if (gm) {
        const int gmRole = actor_role_locked(gm);
        if (gmRole != 3) {
            PV_SDK_LOG("vehicle: host/offline only (GameMode Role=%d, need ROLE_Authority=3); not attempting to "
                       "avoid client desync",
                       gmRole);
            return false;
        }
        FieldInfo bf;
        if (find_property_locked(obj_class_locked(gm), "bAllowVehicles", bf) && bf.className == "BoolProperty") {
            u8 allow = 1;
            if (read_val<u8>(gm + size_t(bf.offset), allow, false) && !allow) {
                PV_SDK_LOG("vehicle: game mode reports bAllowVehicles=0 (vehicles disabled in this round)");
                return false;
            }
        }
        UFuncInfo uf;
        if (find_ufunction_locked(obj_class_locked(gm), "SpawnVehicleForPawn", uf) && uf.parmsSize <= 64) {
            alignas(16) u8 p[64] = {};
            i32 off = -1;
            std::string ty;
            i32 pawnOff = -1, vehOff = -1, retOff = -1;
            if (collect_ufunc_param_locked(uf.fn, "Pawn", off, &ty) && off >= 0 && off + 8 <= i32(uf.parmsSize))
                pawnOff = off;
            if (collect_ufunc_param_locked(uf.fn, "Vehicle", off, &ty) && off >= 0 && off + 8 <= i32(uf.parmsSize))
                vehOff = off;
            if (collect_ufunc_param_locked(uf.fn, "ReturnValue", off, &ty) && off >= 0 && off < 64 &&
                off < i32(uf.parmsSize))
                retOff = off;
            if (pawnOff >= 0 && vehOff >= 0 && retOff >= 0) {
                u64 pawnPtr = g_localPawn;
                std::memcpy(p + pawnOff, &pawnPtr, 8);
                std::memcpy(p + vehOff, &raw, 8);
                if (call_ufunction_locked(gm, uf, p, sizeof(p), "gm.spawnvehicleforpawn")) {
                    const bool ok = p[retOff] != 0;
                    PV_SDK_LOG("vehicle: PavlovGameMode.SpawnVehicleForPawn(%s, %s) -> %d", matched.c_str(), want,
                               ok ? 1 : 0);
                    if (ok) return true;
                }
            } else {
                PV_SDK_LOG("vehicle: SpawnVehicleForPawn parameters unresolved (Pawn=%d Vehicle=%d ReturnValue=%d); "
                           "not dispatching",
                           pawnOff, vehOff, retOff);
            }
        } else {
            PV_SDK_LOG("vehicle: SpawnVehicleForPawn UFunction unavailable on PavlovGameMode");
        }
    } else {
        PV_SDK_LOG("vehicle: no PavlovGameMode instance (not in an active round); trying fallbacks");
    }

    if (!haveXform) {
        PV_SDK_LOG("vehicle: no local transform to build SpawnTransform; aborting");
        return false;
    }

    // Fallback A: PavlovGameMode.SpawnVehicle(SpawnTransform, VehicleID)
    if (gm) {
        UFuncInfo uf;
        if (find_ufunction_locked(obj_class_locked(gm), "SpawnVehicle", uf) && uf.parmsSize <= 160) {
            alignas(16) u8 p[160] = {};
            i32 off = -1;
            std::string ty;
            i32 xfOff = -1, vehOff = -1, retOff = -1;
            if (collect_ufunc_param_locked(uf.fn, "SpawnTransform", off, &ty) && off >= 0 && off + i32(sizeof(xform)) <= 160)
                xfOff = off;
            if (collect_ufunc_param_locked(uf.fn, "VehicleID", off, &ty) && off >= 0 && off + 8 <= 160) vehOff = off;
            if (collect_ufunc_param_locked(uf.fn, "ReturnValue", off, &ty) && off >= 0 && off < 160) retOff = off;
            if (xfOff >= 0 && vehOff >= 0 && retOff >= 0) {
                std::memcpy(p + xfOff, xform, sizeof(xform));
                std::memcpy(p + vehOff, &raw, sizeof(raw));
                if (call_ufunction_locked(gm, uf, p, sizeof(p), "gm.spawnvehicle")) {
                    const bool ok = p[retOff] != 0;
                    PV_SDK_LOG("vehicle: PavlovGameMode.SpawnVehicle(%s, %s) -> %d", matched.c_str(), want,
                               ok ? 1 : 0);
                    if (ok) return true;
                }
            } else {
                PV_SDK_LOG("vehicle: SpawnVehicle parameters unresolved (SpawnTransform=%d VehicleID=%d ReturnValue=%d); "
                           "not dispatching",
                           xfOff, vehOff, retOff);
            }
        }
    }

    PV_SDK_LOG("vehicle: spawn of %s (%s) was not confirmed", matched.c_str(), want);
    return false;
}

// ---------------------------------------------------------------------------
// v0.3.0 OP actions: Kill All Enemies, Instant Plant, Plant Anywhere, Defuse
// Bomb, Detonate Bomb and Give Bomb. These run only on the game thread through
// the ProcessEvent pump; requests are never executed from tick(). Each action
// logs a clear reason when it cannot run (boot menu / non-bomb mode / wrong
// bomb state / pump unavailable).
// ---------------------------------------------------------------------------
u8 action_class_flags_locked(uintptr_t cls) {
    if (!cls) return 0;
    auto it = g_actionClassCache.find(cls);
    if (it != g_actionClassCache.end()) return it->second;
    u8 f = 0;
    if (class_is_a_locked(cls, "Bomb")) f |= 1;
    if (class_is_a_locked(cls, "BombPlantSpot")) f |= 2;
    if (class_is_a_locked(cls, "VHealthComponent")) f |= 8;
    std::string cn;
    if (obj_name_locked(cls, cn)) {
        // Kill All targets live player PavlovPawn instances only. BP_PavlovGhost_C
        // derives from GhostPawn (< VRPawn), not PavlovPawn, so requiring the
        // PavlovPawn base excludes lobby ghosts/spectators while keeping real
        // player pawns and their BP subclasses (BP_NewHDNPawn_C, TTT pawn, ...).
        // Negative class-name filters add defence in depth against AI/Zombie
        // pawn subclasses and bot-driven pawns.
        const bool ghost = cn.find("Ghost") != std::string::npos;
        const bool spectator = cn.find("Spectator") != std::string::npos;
        const bool zombie = cn.find("Zombie") != std::string::npos;
        const bool bot = cn.find("Bot") != std::string::npos;
        if (!ghost && !spectator && !zombie && !bot && class_is_a_locked(cls, "PavlovPawn")) f |= 4;
    }
    if (g_actionClassCache.size() < 16384) g_actionClassCache.emplace(cls, f);
    return f;
}

uintptr_t resolve_pavlov_statics_cdo_locked() {
    if (g_staticsCdo && obj_valid_locked(g_staticsCdo)) {
        std::string cn, on;
        if (obj_class_name_locked(g_staticsCdo, cn) && cn == "PavlovStatics" &&
            obj_name_locked(g_staticsCdo, on) && on.rfind("Default__", 0) == 0)
            return g_staticsCdo;
    }
    g_staticsCdo = 0;
    if (!g_objects.ok || !g_layout.valid) return 0;
    for_each_object_locked([&](uintptr_t obj) {
        if (g_staticsCdo) return;
        std::string cn, on;
        if (!obj_class_name_locked(obj, cn) || cn != "PavlovStatics") return;
        if (!obj_name_locked(obj, on) || on.rfind("Default__", 0) != 0) return;
        if (obj_valid_locked(obj)) g_staticsCdo = obj;
    });
    return g_staticsCdo;
}

bool call_pavlov_static_locked(const char* fnName, void* parms, size_t cap, const char* tag,
                               i32* retOffOut = nullptr, size_t retBytes = 8) {
    if (retOffOut) *retOffOut = -1;
    uintptr_t cdo = resolve_pavlov_statics_cdo_locked();
    if (!cdo) {
        PV_SDK_LOG("%s: Default__PavlovStatics CDO unavailable", tag);
        return false;
    }
    UFuncInfo uf;
    if (!find_ufunction_locked(obj_class_locked(cdo), fnName, uf)) {
        PV_SDK_LOG("%s: PavlovStatics.%s UFunction unavailable", tag, fnName);
        return false;
    }
    if (!parms || cap < size_t(uf.parmsSize)) {
        PV_SDK_LOG("%s: parms buffer too small (%zu < %u)", tag, cap, unsigned(uf.parmsSize));
        return false;
    }
    if (retOffOut) {
        // Resolve ReturnValue by name and fail closed instead of reading a
        // guessed offset if the parameter layout changes in a game update.
        i32 off = -1;
        std::string ty;
        if (!collect_ufunc_param_locked(uf.fn, "ReturnValue", off, &ty) || off < 0 ||
            size_t(off) + retBytes > size_t(uf.parmsSize) || size_t(off) + retBytes > cap) {
            PV_SDK_LOG("%s: PavlovStatics.%s ReturnValue parameter unresolved; not dispatching", tag, fnName);
            return false;
        }
        *retOffOut = off;
    }
    return call_ufunction_locked(cdo, uf, parms, cap, tag);
}

uintptr_t local_world_context_locked() {
    if (g_localPawn && obj_valid_locked(g_localPawn)) return g_localPawn;
    if (g_localPc && obj_valid_locked(g_localPc)) return g_localPc;
    if (g_gameState && obj_valid_locked(g_gameState)) return g_gameState;
    return 0;
}

const char* bomb_state_name(int s) {
    switch (s) {
        case 0: return "StandBy";
        case 1: return "Armed";
        case 2: return "Planted";
        case 3: return "Detonating";
        case 4: return "Detonated";
        case 5: return "Defused";
        default: return "Unknown";
    }
}

i32 bomb_state_locked(uintptr_t bomb) {
    FieldInfo fi;
    if (find_property_locked(obj_class_locked(bomb), "State", fi) &&
        (fi.className == "EnumProperty" || fi.className == "ByteProperty") && fi.offset >= 0) {
        u8 v = 0;
        if (read_val<u8>(bomb + size_t(fi.offset), v, false)) return i32(v);
        return -1;
    }
    u8 v = 0;
    if (read_val<u8>(bomb + 0x6f9, v, false)) return i32(v);
    return -1;
}

int actor_role_locked(uintptr_t actor) {
    if (!actor || !obj_valid_locked(actor)) return -1;
    FieldInfo fi;
    if (find_property_locked(obj_class_locked(actor), "Role", fi) && fi.offset >= 0 &&
        (fi.className == "ByteProperty" || fi.className == "EnumProperty")) {
        u8 v = 0;
        if (read_val<u8>(actor + size_t(fi.offset), v, false)) return int(v);
    }
    // Actor.Role reflected offset verified in the live dump (0x150).
    u8 v = 0;
    if (read_val<u8>(actor + 0x150, v, false)) return int(v);
    return -1;
}

bool bomb_authority_locked(uintptr_t bomb, const char* tag) {
    const int role = actor_role_locked(bomb);
    if (role == 3) return true;  // ROLE_Authority
    PV_SDK_LOG("%s: host/offline only (Bomb Role=%d, need ROLE_Authority=3); not attempting to avoid client desync",
               tag, role);
    return false;
}

i32 bomb_controller_offset_locked(uintptr_t bomb) {
    FieldInfo fi;
    if (find_property_locked(obj_class_locked(bomb), "Controller", fi) &&
        fi.className.find("ObjectProperty") != std::string::npos && fi.offset >= 0)
        return fi.offset;
    return 0x360;
}

bool obj_is_live_bomb_locked(uintptr_t b) {
    if (!b || !obj_valid_locked(b)) return false;
    std::string on;
    if (obj_name_locked(b, on) && on.rfind("Default__", 0) == 0) return false;
    return (action_class_flags_locked(obj_class_locked(b)) & 1) != 0;
}

uintptr_t find_live_bomb_locked() {
    // 1. PavlovStatics.GetBombInstance(WorldContextObject) on the CDO.
    // (PavlovGameMode.PlantedBomb is a WeakObjectProperty, not a raw pointer,
    // so it is not dereferenced directly here.)
    uintptr_t ctx = local_world_context_locked();
    if (ctx) {
        alignas(16) u8 p[32] = {};
        const u64 w = ctx;
        std::memcpy(p, &w, 8);
        i32 retOff = -1;
        if (call_pavlov_static_locked("GetBombInstance", p, sizeof(p), "statics.getbomb", &retOff, 8)) {
            u64 ret = 0;
            std::memcpy(&ret, p + size_t(retOff), 8);
            if (obj_is_live_bomb_locked(uintptr_t(ret))) return uintptr_t(ret);
        }
    }
    // 3. Direct live scan, preferring Armed/Planted bombs over spent ones.
    if (!g_objects.ok || !g_layout.valid) return 0;
    uintptr_t best = 0;
    int bestScore = -1;
    for_each_object_locked([&](uintptr_t obj) {
        if (!obj_is_live_bomb_locked(obj)) return;
        const int st = bomb_state_locked(obj);
        int score = 1;
        if (st == 2) score = 40;
        else if (st == 1) score = 30;
        else if (st == 0) score = 20;
        else if (st == 3) score = 10;
        if (score > bestScore) {
            bestScore = score;
            best = obj;
        }
    });
    return best;
}

bool local_ref_location_locked(double out[3]) {
    out[0] = out[1] = out[2] = 0.0;
    double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1};
    if (g_headCam && read_component_transform_locked(g_headCam, t, q)) {
        for (int i = 0; i < 3; ++i) out[i] = t[i];
        return true;
    }
    if (g_rootComp && read_component_transform_locked(g_rootComp, t, q)) {
        for (int i = 0; i < 3; ++i) out[i] = t[i];
        return true;
    }
    return false;
}

uintptr_t find_bomb_plant_spot_locked(double refLoc[3], bool haveLoc) {
    // 1. PavlovStatics.FindClosestBombPlantSpot(WorldContext, RefLocation).
    uintptr_t ctx = local_world_context_locked();
    if (haveLoc && ctx) {
        alignas(16) u8 p[64] = {};
        const u64 w = ctx;
        std::memcpy(p, &w, 8);
        std::memcpy(p + 8, refLoc, 24);
        i32 retOff = -1;
        if (call_pavlov_static_locked("FindClosestBombPlantSpot", p, sizeof(p), "statics.findspot", &retOff, 8)) {
            u64 ret = 0;
            std::memcpy(&ret, p + size_t(retOff), 8);
            const uintptr_t spot = uintptr_t(ret);
            if (spot && obj_valid_locked(spot) && (action_class_flags_locked(obj_class_locked(spot)) & 2))
                return spot;
        }
    }
    // 2. Direct scan for the nearest live BombPlantSpot actor.
    if (!g_objects.ok || !g_layout.valid) return 0;
    uintptr_t best = 0;
    double bestD2 = 1e30;
    for_each_object_locked([&](uintptr_t obj) {
        if (!obj_valid_locked(obj)) return;
        std::string on;
        if (obj_name_locked(obj, on) && on.rfind("Default__", 0) == 0) return;
        if (!(action_class_flags_locked(obj_class_locked(obj)) & 2)) return;
        if (!haveLoc) {
            if (!best) best = obj;
            return;
        }
        uintptr_t root = 0;
        double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1};
        if (!read_object_property_locked(obj, "RootComponent", root) ||
            !read_component_transform_locked(root, t, q))
            return;
        const double dx = t[0] - refLoc[0], dy = t[1] - refLoc[1], dz = t[2] - refLoc[2];
        const double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < bestD2) {
            bestD2 = d2;
            best = obj;
        }
    });
    return best;
}

void action_plant_bomb_locked(bool anywhere) {
    const char* tag = anywhere ? "plantanywhere" : "instantplant";
    if (!g_localPawn || !obj_valid_locked(g_localPawn)) {
        PV_SDK_LOG("%s: local pawn unavailable", tag);
        return;
    }
    uintptr_t bomb = find_live_bomb_locked();
    if (!bomb) {
        PV_SDK_LOG("%s: no live Bomb instance found (not a bomb mode or round not active)", tag);
        return;
    }
    const int before = bomb_state_locked(bomb);
    if (before == 2) {
        PV_SDK_LOG("%s: bomb already planted (state=Planted)", tag);
        return;
    }
    if (before != 0 && before != 1) {
        PV_SDK_LOG("%s: bomb not plantable (state=%s(%d))", tag, bomb_state_name(before), before);
        return;
    }
    if (!bomb_authority_locked(bomb, tag)) return;

    const i32 ctrlOff = bomb_controller_offset_locked(bomb);
    u64 origCtrl = 0;
    const bool readCtrl = read_u64(bomb + size_t(ctrlOff), origCtrl);
    const bool validCtrl = readCtrl && origCtrl && obj_valid_locked(uintptr_t(origCtrl));
    const bool localCtrl = validCtrl && ((g_rightCtrl && uintptr_t(origCtrl) == g_rightCtrl) ||
                                         (g_leftCtrl && uintptr_t(origCtrl) == g_leftCtrl));
    if (!anywhere) {
        // Instant Plant skips the plant-hold timer for the Armed bomb in your
        // hands. It never fabricates a Controller: the bomb must already be
        // Armed with a valid Controller bound (the local player's hand).
        if (before != 1) {
            PV_SDK_LOG("instantplant: bomb is %s, not armed/held (pick it up first, or use Plant Anywhere "
                       "to force-plant a StandBy bomb)",
                       bomb_state_name(before));
            return;
        }
        if (!validCtrl) {
            PV_SDK_LOG("instantplant: bomb is Armed but has no valid Controller bound (not held); use Plant Anywhere");
            return;
        }
        if (!localCtrl) {
            PV_SDK_LOG("instantplant: bomb Controller=%p is not a resolved local hand controller; use Plant Anywhere",
                       (void*) uintptr_t(origCtrl));
            return;
        }
    }

    double loc[3] = {0, 0, 0};
    const bool haveLoc = local_ref_location_locked(loc);
    uintptr_t spot = find_bomb_plant_spot_locked(loc, haveLoc);
    if (!spot) {
        PV_SDK_LOG("%s: no BombPlantSpot found for this map/mode", tag);
        return;
    }
    UFuncInfo uf;
    if (!find_ufunction_locked(obj_class_locked(bomb), "PlantAt", uf) || uf.parmsSize > 32) {
        PV_SDK_LOG("%s: Bomb.PlantAt UFunction unavailable", tag);
        return;
    }
    // Resolve both UFunction parameters before touching the bomb. Fail closed
    // when a name no longer resolves instead of writing at a guessed offset.
    alignas(16) u8 p[32] = {};
    i32 spotOff = -1, forceOff = -1, off = -1;
    std::string ty;
    if (!collect_ufunc_param_locked(uf.fn, "Spot", off, &ty) || off < 0 || off + 8 > i32(uf.parmsSize))
        spotOff = -1;
    else
        spotOff = off;
    if (!collect_ufunc_param_locked(uf.fn, "bForce", off, &ty) || off < 0 || off >= 32 || off >= i32(uf.parmsSize))
        forceOff = -1;
    else
        forceOff = off;
    if (spotOff < 0 || forceOff < 0) {
        PV_SDK_LOG("%s: Bomb.PlantAt parameters unresolved (Spot=%d bForce=%d); not dispatching", tag, spotOff, forceOff);
        return;
    }
    // PlantAt native flow: Spot must be non-null. An Armed bomb (State=1)
    // requires a non-null Controller; a StandBy bomb (State=0) requires
    // bForce=1 and accepts a null Controller (no instigator). Only Plant
    // Anywhere modifies the Controller field: an Armed bomb with a missing
    // Controller borrows a local VRItemController, and a stale pointer on a
    // StandBy bomb is zeroed so the helper never dereferences it. On failure or
    // when the bomb did not become Planted the previous value is restored only
    // if the field still holds what we wrote; on success the native result is
    // left untouched.
    bool ctrlTouched = false;
    u64 ctrlWritten = 0;
    const char* ctrlMode = validCtrl ? (localCtrl ? "existing-local" : "existing") : "none";
    if (anywhere && !validCtrl && before == 1) {
        u64 bindCtrl = 0;
        if (g_rightCtrl && obj_valid_locked(g_rightCtrl)) bindCtrl = g_rightCtrl;
        else if (g_leftCtrl && obj_valid_locked(g_leftCtrl)) bindCtrl = g_leftCtrl;
        if (!bindCtrl) {
            PV_SDK_LOG("%s: bomb is Armed and Controller is null/invalid; no local VRItemController to borrow", tag);
            return;
        }
        ctrlWritten = bindCtrl;
        ctrlTouched = write_u64(bomb + size_t(ctrlOff), bindCtrl);
        ctrlMode = "temp-local";
    } else if (anywhere && !validCtrl && origCtrl != 0) {
        // StandBy with a stale (possibly dangling) Controller pointer: take
        // the native null-controller branch instead of letting PlantAt call
        // the controller helper on a dead object.
        ctrlWritten = 0;
        ctrlTouched = write_u64(bomb + size_t(ctrlOff), 0);
        ctrlMode = "temp-null(stale)";
    }

    u64 spotPtr = spot;
    std::memcpy(p + spotOff, &spotPtr, 8);
    p[forceOff] = 1;
    const bool dispatched = call_ufunction_locked(bomb, uf, p, sizeof(p), "bomb.plantat");
    const int after = bomb_state_locked(bomb);
    if (ctrlTouched && (!dispatched || after != 2)) {
        u64 cur = 0;
        if (read_u64(bomb + size_t(ctrlOff), cur) && cur == ctrlWritten) {
            if (!write_u64(bomb + size_t(ctrlOff), origCtrl))
                PV_SDK_LOG("%s: failed to restore bomb Controller field after PlantAt", tag);
        } else {
            PV_SDK_LOG("%s: bomb Controller changed during PlantAt (now %p); leaving native value", tag, (void*) uintptr_t(cur));
        }
    }
    PV_SDK_LOG("%s: Bomb.PlantAt(spot=%p, bForce=1, ctrl=%s) dispatched=%d state %s(%d)->%s(%d)%s", tag,
               (void*) spot, ctrlMode, dispatched ? 1 : 0, bomb_state_name(before), before, bomb_state_name(after),
               after, after == 2 ? "" : " (no effect)");
}

void action_defuse_bomb_locked() {
    if (!g_localPawn || !obj_valid_locked(g_localPawn)) {
        PV_SDK_LOG("defuse: local pawn unavailable");
        return;
    }
    uintptr_t bomb = find_live_bomb_locked();
    if (!bomb) {
        PV_SDK_LOG("defuse: no live Bomb instance found (not a bomb mode or round not active)");
        return;
    }
    const int before = bomb_state_locked(bomb);
    if (before != 2) {
        PV_SDK_LOG("defuse: bomb is not planted (state=%s(%d))", bomb_state_name(before), before);
        return;
    }
    if (!bomb_authority_locked(bomb, "defuse")) return;
    UFuncInfo uf;
    if (!find_ufunction_locked(obj_class_locked(bomb), "Defuse", uf) || uf.parmsSize > 32) {
        PV_SDK_LOG("defuse: Bomb.Defuse UFunction unavailable");
        return;
    }
    alignas(16) u8 p[32] = {};
    i32 defOff = -1, snipOff = -1, off = -1;
    std::string ty;
    if (!collect_ufunc_param_locked(uf.fn, "Defuser", off, &ty) || off < 0 || off + 8 > i32(uf.parmsSize))
        defOff = -1;
    else
        defOff = off;
    if (!collect_ufunc_param_locked(uf.fn, "bSnipped", off, &ty) || off < 0 || off >= 32 || off >= i32(uf.parmsSize))
        snipOff = -1;
    else
        snipOff = off;
    if (defOff < 0 || snipOff < 0) {
        PV_SDK_LOG("defuse: Bomb.Defuse parameters unresolved (Defuser=%d bSnipped=%d); not dispatching", defOff, snipOff);
        return;
    }
    const u64 defuser = g_localPawn;
    std::memcpy(p + defOff, &defuser, 8);
    p[snipOff] = 0;
    const bool dispatched = call_ufunction_locked(bomb, uf, p, sizeof(p), "bomb.defuse");
    const int after = bomb_state_locked(bomb);
    PV_SDK_LOG("defuse: Bomb.Defuse(defuser=%p, bSnipped=0) dispatched=%d state %s(%d)->%s(%d)%s", (void*) defuser,
               dispatched ? 1 : 0, bomb_state_name(before), before, bomb_state_name(after), after,
               after == 5 ? "" : " (no effect)");
}

void action_detonate_bomb_locked() {
    uintptr_t bomb = find_live_bomb_locked();
    if (!bomb) {
        PV_SDK_LOG("detonate: no live Bomb instance found (not a bomb mode or round not active)");
        return;
    }
    const int before = bomb_state_locked(bomb);
    if (before == 4 || before == 5) {
        PV_SDK_LOG("detonate: bomb already %s", bomb_state_name(before));
        return;
    }
    // Native Bomb.Detonate only acts when the bomb's Actor.Role is
    // ROLE_Authority (3); on a client it is a silent no-op, so say so.
    if (!bomb_authority_locked(bomb, "detonate")) return;
    UFuncInfo uf;
    if (!find_ufunction_locked(obj_class_locked(bomb), "Detonate", uf) || uf.parmsSize > 16) {
        PV_SDK_LOG("detonate: Bomb.Detonate UFunction unavailable");
        return;
    }
    alignas(16) u8 p[16] = {};
    const bool dispatched = call_ufunction_locked(bomb, uf, p, sizeof(p), "bomb.detonate");
    const int after = bomb_state_locked(bomb);
    PV_SDK_LOG("detonate: Bomb.Detonate dispatched=%d state %s(%d)->%s(%d)%s", dispatched ? 1 : 0,
               bomb_state_name(before), before, bomb_state_name(after), after,
               after == 4 ? "" : " (no effect)");
}

void action_give_bomb_locked() {
    if (!g_localPawn || !obj_valid_locked(g_localPawn)) {
        PV_SDK_LOG("givebomb: local pawn unavailable");
        return;
    }
    uintptr_t bomb = find_live_bomb_locked();
    if (!bomb) {
        PV_SDK_LOG("givebomb: no live Bomb instance found (not a bomb mode or round not active)");
        return;
    }
    const int before = bomb_state_locked(bomb);
    if (before == 2) {
        PV_SDK_LOG("givebomb: bomb is already planted; cannot give");
        return;
    }
    if (before < 0 || before >= 3) {
        PV_SDK_LOG("givebomb: bomb state %s(%d) cannot be given", bomb_state_name(before), before);
        return;
    }
    UFuncInfo uf;
    if (!find_ufunction_locked(obj_class_locked(g_localPawn), "GiveBomb", uf) || uf.parmsSize > 32) {
        PV_SDK_LOG("givebomb: PavlovPawn.GiveBomb UFunction unavailable on local pawn");
        return;
    }
    const int localRole = actor_role_locked(g_localPawn);
    if (localRole != 3) {
        PV_SDK_LOG("givebomb: host/offline only (local pawn Role=%d, need ROLE_Authority=3); not attempting", localRole);
        return;
    }
    if (uf.flags & (0x00000040u | 0x00000080u)) {  // FUNC_Net / FUNC_NetReliable
        PV_SDK_LOG("givebomb: PavlovPawn.GiveBomb carries Net RPC flags (0x%x); refusing to avoid a server RPC", uf.flags);
        return;
    }
    alignas(16) u8 p[32] = {};
    i32 bombOff = -1, off = -1;
    std::string ty;
    if (!collect_ufunc_param_locked(uf.fn, "Bomb", off, &ty) || off < 0 || off + 8 > i32(uf.parmsSize))
        bombOff = -1;
    else
        bombOff = off;
    if (bombOff < 0) {
        PV_SDK_LOG("givebomb: PavlovPawn.GiveBomb Bomb parameter unresolved; not dispatching");
        return;
    }
    u64 bombPtr = bomb;
    std::memcpy(p + bombOff, &bombPtr, 8);
    const bool invoked = call_ufunction_locked(g_localPawn, uf, p, sizeof(p), "pawn.givebomb");
    const int after = bomb_state_locked(bomb);
    bool carrying = false;
    if (invoked) {
        UFuncInfo cf;
        if (find_ufunction_locked(obj_class_locked(g_localPawn), "IsCarryingBomb", cf) && cf.parmsSize <= 16) {
            i32 roff = -1;
            std::string rty;
            if (collect_ufunc_param_locked(cf.fn, "ReturnValue", roff, &rty) && roff >= 0 && roff < 16 &&
                roff < i32(cf.parmsSize)) {
                alignas(16) u8 cp[16] = {};
                if (call_ufunction_locked(g_localPawn, cf, cp, sizeof(cp), "pawn.iscarryingbomb"))
                    carrying = cp[roff] != 0;
            } else {
                PV_SDK_LOG("givebomb: IsCarryingBomb ReturnValue parameter unresolved; skipping carry check");
            }
        }
    }
    PV_SDK_LOG("givebomb: PavlovPawn.GiveBomb(%p) dispatched=%d carrying=%d local_role=%d state %s(%d)->%s(%d)",
               (void*) bomb, invoked ? 1 : 0, carrying ? 1 : 0, actor_role_locked(g_localPawn), bomb_state_name(before),
               before, bomb_state_name(after), after);
}

void action_kill_all_locked() {
    if (!g_localPc || !g_localPawn || !obj_valid_locked(g_localPc) || !obj_valid_locked(g_localPawn)) {
        PV_SDK_LOG("killall: local pawn unavailable");
        return;
    }
    const int localRole = actor_role_locked(g_localPawn);
    if (localRole != 3) {
        PV_SDK_LOG("killall: host/offline only (local pawn Role=%d, need ROLE_Authority=3); not attempting", localRole);
        return;
    }
    auto read_team = [](uintptr_t obj) -> int {
        if (!obj || !obj_valid_locked(obj)) return -1;
        FieldInfo f;
        if (find_property_locked(obj_class_locked(obj), "TeamId", f) && f.className == "IntProperty") {
            i32 v = -1;
            if (read_i32(obj + size_t(f.offset), v)) return int(v);
        }
        return -1;
    };
    int localTeam = read_team(g_localPs);
    if (localTeam < 0) localTeam = read_team(g_localPawn);
    const int teamMode = team_mode_locked();
    if (teamMode == 0 && localTeam < 0) {
        PV_SDK_LOG("killall: local team unavailable with Game Teams override; not attempting (use FFA override to kill everyone)");
        return;
    }
    uintptr_t pcPawn = 0;
    for (const char* pp : {"Pawn", "AcknowledgedPawn", "Character"}) {
        if (read_object_property_locked(g_localPc, pp, pcPawn)) break;
    }
    std::vector<uintptr_t> healths;
    int skippedTeam = 0, skippedDead = 0, noHealth = 0;
    if (g_objects.ok && g_layout.valid) {
        for_each_object_locked([&](uintptr_t obj) {
            if (!obj || obj == g_localPawn || (pcPawn && obj == pcPawn) || !obj_valid_locked(obj)) return;
            const uintptr_t cls = obj_class_locked(obj);
            if (!(action_class_flags_locked(cls) & 4)) return;
            std::string on;
            if (obj_name_locked(obj, on) && on.rfind("Default__", 0) == 0) return;
            if (teamMode == 2) {
                ++skippedTeam;
                return;
            }
            if (teamMode == 0) {
                int team = -1;
                uintptr_t ps = 0;
                if (read_object_property_locked(obj, "PlayerState", ps) && obj_valid_locked(ps)) team = read_team(ps);
                if (team < 0) team = read_team(obj);
                // Unknown team = skip: never risk killing a teammate because a
                // target pawn's team could not be resolved.
                if (team < 0 || team == localTeam) {
                    ++skippedTeam;
                    return;
                }
            }
            uintptr_t hc = 0;
            if (!read_object_property_locked(obj, "HealthComponent", hc) || !obj_valid_locked(hc) ||
                !(action_class_flags_locked(obj_class_locked(hc)) & 8)) {
                ++noHealth;
                return;
            }
            const uintptr_t hcls = obj_class_locked(hc);
            bool dead = false;
            FieldInfo df, hf;
            if (find_property_locked(hcls, "bDead", df) && df.className == "BoolProperty" && df.offset >= 0) {
                u8 dv = 0;
                if (read_val<u8>(hc + size_t(df.offset), dv, false)) dead = dv != 0;
            }
            if (find_property_locked(hcls, "Health", hf) && hf.className == "FloatProperty" && hf.offset >= 0) {
                float hp = 0.f;
                if (read_val(hc + size_t(hf.offset), hp, false) && hp <= 0.f) dead = true;
            }
            if (dead) {
                ++skippedDead;
                return;
            }
            healths.push_back(hc);
        });
    }
    int killedNative = 0, fallback = 0, noEffect = 0;
    for (uintptr_t hc : healths) {
        if (!obj_valid_locked(hc)) continue;
        const uintptr_t hcls = obj_class_locked(hc);
        FieldInfo hf, df;
        const bool hasHealth =
            find_property_locked(hcls, "Health", hf) && hf.className == "FloatProperty" && hf.offset >= 0;
        const bool hasDead =
            find_property_locked(hcls, "bDead", df) && df.className == "BoolProperty" && df.offset >= 0;
        auto hc_dead = [&]() {
            bool dead = false;
            if (hasDead) {
                u8 dv = 0;
                if (read_val<u8>(hc + size_t(df.offset), dv, false) && dv) dead = true;
            }
            if (!dead && hasHealth) {
                float hp = 1.f;
                if (read_val<float>(hc + size_t(hf.offset), hp, false) && hp <= 0.f) dead = true;
            }
            return dead;
        };
        bool dispatched = false;
        UFuncInfo kf;
        if (find_ufunction_locked(hcls, "Kill", kf) && kf.parmsSize == 0) {
            alignas(16) u8 kp[16] = {};
            dispatched = call_ufunction_locked(hc, kf, kp, sizeof(kp), "vhealth.kill");
        }
        if (hc_dead()) {
            ++killedNative;
            continue;
        }
        if (dispatched) ++noEffect;
        bool wrote = false;
        if (hasHealth && write_f32(hc + size_t(hf.offset), 0.f)) wrote = true;
        if (hasDead && write_u8(hc + size_t(df.offset), 1)) wrote = true;
        if (wrote) ++fallback;
    }
    PV_SDK_LOG("killall: enemies=%zu killed=%d fallback=%d no_effect=%d skipped_team=%d skipped_dead=%d no_health=%d "
               "team_mode=%d local_team=%d",
               healths.size(), killedNative, fallback, noEffect, skippedTeam, skippedDead, noHealth, teamMode,
               localTeam);
}

void queue_pending_spawn_locked(u8 kind, int option) {
    if (g_pendingSpawns.size() >= 16) g_pendingSpawns.erase(g_pendingSpawns.begin());
    PendingSpawn p;
    p.kind = kind;
    p.option = option;
    p.queuedTick = g_ticks.load();
    g_pendingSpawns.push_back(p);
    g_pendingSpawnCount.store(unsigned(g_pendingSpawns.size()));
    PV_SDK_LOG("queued spawn kind=%u option=%d tick=%u", unsigned(kind), option, p.queuedTick);
}

int drain_pending_spawns_locked() {
    if (g_pendingSpawns.empty()) {
        g_pendingSpawnCount.store(0);
        return 0;
    }
    std::vector<PendingSpawn> items;
    items.swap(g_pendingSpawns);
    g_pendingSpawnCount.store(0);
    int done = 0;
    for (const auto& it : items) {
        if (it.kind == kPendingGun) {
            execute_gun_spawn_locked(it.option);
            ++done;
        } else if (it.kind == kPendingVehicle) {
            execute_vehicle_spawn_locked(it.option);
            ++done;
        } else if (it.kind == kPendingKillAll) {
            action_kill_all_locked();
            ++done;
        } else if (it.kind == kPendingInstantPlant) {
            action_plant_bomb_locked(false);
            ++done;
        } else if (it.kind == kPendingPlantAnywhere) {
            action_plant_bomb_locked(true);
            ++done;
        } else if (it.kind == kPendingDefuse) {
            action_defuse_bomb_locked();
            ++done;
        } else if (it.kind == kPendingDetonate) {
            action_detonate_bomb_locked();
            ++done;
        } else if (it.kind == kPendingGiveBomb) {
            action_give_bomb_locked();
            ++done;
        } else if (it.kind == kPendingRefillAmmo) {
            action_refill_ammo_now_locked();
            ++done;
        } else if (it.kind == kPendingKillNearest) {
            action_kill_nearest_locked();
            ++done;
        } else if (it.kind == kPendingCoverage) {
            action_log_coverage_locked();
            ++done;
        } else if (it.kind == kPendingDumpPlayers) {
            action_dump_players_locked();
            ++done;
        } else if (it.kind == kPendingRebind) {
            action_rebind_local_locked();
            ++done;
        } else if (it.kind == kPendingDumpHeld) {
            action_dump_held_locked();
            ++done;
        }
    }
    return done;
}

void clear_pending_spawns_locked() {
    g_pendingSpawns.clear();
    g_pendingSpawnCount.store(0);
    g_pumpSkipLogged = false;
}

// Baseline values for the currently held weapon so recoil / spread / magazine /
// fire-rate / reload edits are restored cleanly when released or when the gun
// changes.
struct GunBaseline {
    uintptr_t gun = 0;
    uintptr_t gunCls = 0;
    uintptr_t mag = 0;
    uintptr_t magCls = 0;
    bool valid = false;
    bool recoilMulDriven = false;
    bool spreadDriven = false;
    bool magDriven = false;
    bool fireRateDriven = false;
    bool fireDelayDriven = false;
    bool thresholdDriven = false;
    bool reloadDriven = false;
    bool magReloadDriven = false;
    bool timerDriven = false;
    bool kickDriven = false;
    bool boltDriven = false;
    bool muzzleDriven = false;
    bool magEjectDriven = false;
    bool easyMagDriven = false;
    bool magSlapDriven = false;
    bool burstCountDriven = false;
    bool burstDelayDriven = false;
    bool evenSpreadDriven = false;
    bool recoilRecoveryDriven = false;
    bool invertRollDriven = false;
    bool quickReloadDriven = false;
    bool muzzleDurDriven = false;
    bool recoilPerBulletDriven = false;
    bool recoilNormDriven = false;
    bool pivotRecoveryDriven = false;
    bool recoilPullbackDriven = false;
    bool limitedSpreadDriven = false;
    bool cockingDriven = false;
    bool magChamberDriven = false;
    bool magGrabDriven = false;
    bool magSlapSensDriven = false;
    bool fullMergeDriven = false;
    bool pocketGunDriven = false;
    bool pocketMagDriven = false;
    bool recoilTransientDriven = false;
    float recoil = 0.f, pivotRecoil = 0.f, recoilMul = 1.f;
    float spread = 0.f, evenSpread = 0.f;
    float fireRate = 0.f, fireDelay = 0.f, fireThreshold = 0.f;
    float reloadCooldown = 0.f, manualReloadCooldown = 0.f;
    float insertTime = 0.f, magSlideTime = 0.f, noInsertDelay = 0.f;
    float recoilAngleMul = 1.f, recoilAngleLateralMul = 1.f, recoilTranslatMul = 1.f;
    float pivotRecoilMul = 1.f, pivotRecoilLateralMul = 1.f, recoilCurveScale = 1.f;
    float boltReleaseCooldown = 0.f, slideReleaseTime = 0.f;
    float muzzleFlashScale = 1.f;
    float magEjectMultiplier = 1.f;
    i32 maxBullets = 0;
    u8 easyMagSlide = 0;
    u8 allowMagSlap = 0;
    float slapReinsertTime = 0.15f;
    i32 burstCount = 0;
    float burstDelay = 0.f;
    u8 useEvenSpread = 0;
    float counterRecoilDuration = 1.f;
    u8 invertRollRecoil = 0;
    u8 takeBulletOnQuickReload = 0;
    float muzzleFlashDuration = 0.1f;
    float recoilPerBullet = 0.5f;
    float recoilNormalizationRate = 4.f;
    float counterPivotRecoilDuration = 1.f;
    float counterRecoilPullback = 0.95f;
    float limitedBulletSpraySpreadMul = 4.f;
    u8 skipFirstCock = 0;
    u8 disableCocking = 0;
    u8 reloadChamberByMagazine = 0;
    u8 chamberOnMagazine = 0;
    float magGrabRateMax = 0.25f;
    u8 gunCanBePocketed = 0;
    float slapVelocityThreshold = 90.f;
    float slapForwardThreshold = 0.68f;
    u8 forceFullMerge = 0;
    u8 mergeAmmoCount = 0;
    u8 magCanBePocketed = 0;
};
GunBaseline g_gunBase;

// Captured baselines only stay valid while the original object still occupies
// its GObjects slot with the same class (slots can be recycled after GC).
bool gun_baseline_valid_locked() { return g_gunBase.valid && same_object_class_locked(g_gunBase.gun, g_gunBase.gunCls); }
bool mag_baseline_valid_locked() { return g_gunBase.mag != 0 && same_object_class_locked(g_gunBase.mag, g_gunBase.magCls); }

constexpr int kMovementModTotal = 26;  // speed, sprint, sprint accel, crouch, crouch height, ADS speed, gravity, aircontrol, aircontrol boost, friction, braking, step, stop, accel, slopes x2, air momentum x2, velocity, fly bounds x2, fall damage x3, jump height, extra jumps

bool gun_any_driven_locked() {
    return (g_gunBase.valid && (g_gunBase.recoilMulDriven || g_gunBase.spreadDriven || g_gunBase.magDriven ||
                                g_gunBase.fireRateDriven || g_gunBase.fireDelayDriven || g_gunBase.thresholdDriven ||
                                g_gunBase.reloadDriven || g_gunBase.magReloadDriven || g_gunBase.timerDriven ||
                                g_gunBase.kickDriven || g_gunBase.boltDriven || g_gunBase.muzzleDriven ||
                                g_gunBase.magEjectDriven || g_gunBase.easyMagDriven || g_gunBase.magSlapDriven ||
                                g_gunBase.burstCountDriven || g_gunBase.burstDelayDriven ||
                                g_gunBase.evenSpreadDriven ||
                                g_gunBase.recoilRecoveryDriven || g_gunBase.invertRollDriven ||
                                g_gunBase.quickReloadDriven || g_gunBase.muzzleDurDriven ||
                                g_gunBase.recoilPerBulletDriven || g_gunBase.recoilNormDriven ||
                                g_gunBase.pivotRecoveryDriven || g_gunBase.recoilPullbackDriven ||
                                g_gunBase.limitedSpreadDriven || g_gunBase.cockingDriven ||
                                g_gunBase.magChamberDriven || g_gunBase.magGrabDriven ||
                                g_gunBase.magSlapSensDriven || g_gunBase.fullMergeDriven ||
                                g_gunBase.pocketGunDriven || g_gunBase.pocketMagDriven ||
                                g_gunBase.recoilTransientDriven)) ||
           g_fly.active;
}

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
    return std::clamp(slider_value_locked("movement_gravity", 1.0f), 0.0f, 5.0f);
}

int friction_mode_locked() {
    const ModState* s = state_locked("movement_friction");
    return s ? std::clamp(s->cycle, 0, 2) : 0;
}

int team_mode_locked() {
    const ModState* s = state_locked("visuals_teammode");
    return s ? std::clamp(s->cycle, 0, 2) : 0;
}

bool ammo_refill_active_locked() {
    return toggle_locked("weapons_infammo") || toggle_locked("op_rage");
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
    clear_float_binding_locked(g_bGroundFriction, "movement_friction");
    clear_float_binding_locked(g_bBraking, "movement_friction");
    clear_float_binding_locked(g_bFov, "visuals_fov");
    clear_float_binding_locked(g_bHealth, "player_godmode");
    clear_float_binding_locked(g_bDamageMul, "player_godmode");
    clear_float_binding_locked(g_bSprintMul, "movement_sprint");
    clear_float_binding_locked(g_bStepHeight, "movement_stepheight");
    clear_float_binding_locked(g_bInstantStop, "movement_instantstop");
    clear_float_binding_locked(g_bAccel, "movement_accel");
    clear_float_binding_locked(g_bMaxFlySpeed, "movement_fly");
    clear_float_binding_locked(g_bBrakingFlying, "movement_fly");
    clear_float_binding_locked(g_bADSSpeed, "movement_adsspeed");
    clear_float_binding_locked(g_bSprintAccel, "movement_sprintaccel");
    clear_float_binding_locked(g_bWalkableAngle, "movement_steepslopes");
    clear_float_binding_locked(g_bWalkableZ, "movement_steepslopes");
    clear_float_binding_locked(g_bFallingFriction, "movement_airmomentum");
    clear_float_binding_locked(g_bBrakingFalling, "movement_airmomentum");
    clear_float_binding_locked(g_bSlowMul, "player_noslow");
    clear_float_binding_locked(g_bMaxSlow, "player_noslow");
    clear_float_binding_locked(g_bHitSlow, "player_noslow");
    clear_int_binding_locked(g_bArmour, "player_infinitearmor");
    clear_int_binding_locked(g_bHelmet, "player_infinitearmor");
    clear_int_binding_locked(g_bCash, "player_infinitecash");
    clear_int_binding_locked(g_bRespawn, "player_instantrespawn");
    clear_bool_binding_locked(g_bInvul, "player_godmode");
    clear_bool_binding_locked(g_bHealthDead, "player_godmode");
    clear_bool_binding_locked(g_bApplyFallDamage, "movement_nofalldamage");
    clear_bool_binding_locked(g_bGameNoFall, "movement_nofalldamage");
    clear_bool_binding_locked(g_bCheatFlying, "movement_fly");
    clear_bool_binding_locked(g_bCamClipProtect, "player_cameraclip");
    clear_bool_binding_locked(g_bVRPawnCamClip, "player_cameraclip");
    clear_bool_binding_locked(g_bOOBEnabled, "player_oob");
    clear_bool_binding_locked(g_bUnderPlaySpaceExploit, "player_oob");
    clear_bool_binding_locked(g_bVirtualStock, "player_virtualstock");
    clear_float_binding_locked(g_bPlaySpaceKillDelay, "player_oob");
    clear_float_binding_locked(g_bVignetteMul, "player_vignette");
    clear_float_binding_locked(g_bVignetteIntensity, "player_vignette");
    clear_float_binding_locked(g_bVignetteTarget, "player_vignette");
    clear_float_binding_locked(g_bSpawnProt, "player_spawnprotect");
    clear_float_binding_locked(g_bFootstepInterval, "player_silentsteps");
    clear_float_binding_locked(g_bMinFootstepInterval, "player_silentsteps");
    clear_float_binding_locked(g_bCrouchedHalfHeight, "movement_crouchheight");
    clear_float_binding_locked(g_bAirControlBoost, "movement_aircontrolboost");
    clear_float_binding_locked(g_bFallDamage, "movement_nofalldamage");
    clear_float_binding_locked(g_bRespawnExtra, "player_instantrespawn");
    clear_float_binding_locked(g_bMaxHealth, "player_maxhealth");
    clear_float_binding_locked(g_bHeightOffset, "player_heightoffset");
    clear_float_binding_locked(g_bTeleportFade, "player_teleportfade");
    clear_float_binding_locked(g_bJumpZ, "movement_jumpheight");
    clear_int_binding_locked(g_bJumpMax, "movement_multijump");
    clear_bool_binding_locked(g_bRightHanded, "player_lefthanded");
    g_fVelocity = FieldInfo{};
    g_fTriggerRatio = FieldInfo{};
    g_fLeftTriggerRatio = FieldInfo{};
    g_hasVelocity = g_hasTriggerRatio = false;
    g_hasLeftTriggerRatio = false;
    g_armorRegenAcc = g_helmetRegenAcc = 0.f;
}

// Calls CharacterMovementComponent.SetMovementMode(Mode, NewCustomMode)
// through ProcessEvent so the engine performs its full movement-mode
// transition (including starting flight from the ground while standing on an
// object) instead of us only flipping the MovementMode byte.
bool set_movement_mode_locked(uintptr_t comp, u8 mode, u8 custom) {
    if (!comp || !obj_valid_locked(comp)) return false;
    UFuncInfo uf;
    if (!find_ufunction_locked(obj_class_locked(comp), "SetMovementMode", uf)) return false;
    alignas(16) u8 buf[64] = {};
    if (size_t(uf.parmsSize) > sizeof(buf)) return false;
    i32 modeOff = 0, customOff = 1;
    i32 off = -1;
    std::string type;
    if (collect_ufunc_param_locked(uf.fn, "NewMovementMode", off, &type) && off >= 0 && off < int(sizeof(buf)))
        modeOff = off;
    else if (collect_ufunc_param_locked(uf.fn, "Mode", off, &type) && off >= 0 && off < int(sizeof(buf)))
        modeOff = off;
    off = -1;
    if (collect_ufunc_param_locked(uf.fn, "NewCustomMode", off, &type) && off >= 0 && off < int(sizeof(buf)))
        customOff = off;
    buf[modeOff] = mode;
    buf[customOff] = custom;
    return call_ufunction_locked(comp, uf, buf, sizeof(buf), "SetMovementMode");
}

void stop_fly_locked() {
    if (!g_fly.active) return;
    const uintptr_t comp = g_fly.comp;
    g_fly.active = false;
    if (same_object_class_locked(comp, g_fly.compCls)) {
        // Restore the saved movement mode through the engine first so it
        // leaves MOVE_Flying cleanly, then restore captured fields/velocity.
        if (g_fly.hasMode)
            set_movement_mode_locked(comp, g_fly.savedMode, g_fly.hasCustom ? g_fly.savedCustom : 0);
        if (g_fly.hasMode && g_fly.modeOff >= 0) write_u8(comp + size_t(g_fly.modeOff), g_fly.savedMode);
        if (g_fly.hasCustom && g_fly.customOff >= 0)
            write_u8(comp + size_t(g_fly.customOff), g_fly.savedCustom);
        if (g_hasVelocity && g_fVelocity.offset >= 0) {
            const double zero[3] = {0.0, 0.0, 0.0};
            write_mem_doubles(comp + size_t(g_fVelocity.offset), zero);
        }
        if (g_bMaxFlySpeed.resolved) {
            set_float_field_locked(comp, g_bMaxFlySpeed.field, g_bMaxFlySpeed.baseline);
            g_bMaxFlySpeed.last = g_bMaxFlySpeed.baseline;
        }
        if (g_bBrakingFlying.resolved) {
            set_float_field_locked(comp, g_bBrakingFlying.field, g_bBrakingFlying.baseline);
            g_bBrakingFlying.last = g_bBrakingFlying.baseline;
        }
        // Fly Mode zeroes MaxAcceleration so the game's own stick acceleration
        // cannot fight the direct velocity write. Restore the Acceleration
        // slider's effective value (or the captured baseline at 1x).
        if (g_bAccel.resolved) {
            const float accelMul = std::clamp(slider_mul_locked("movement_accel", 1.0f), 0.1f, 10.0f);
            const float restore = g_bAccel.baseline * accelMul;
            set_float_field_locked(comp, g_bAccel.field, restore);
            g_bAccel.last = restore;
            g_bAccel.wasDriven = std::fabs(accelMul - 1.0f) > 0.001f;
        }
        if (g_bCheatFlying.resolved && g_bCheatFlying.wasDriven)
            write_u8(comp + size_t(g_bCheatFlying.field.offset), g_bCheatFlying.baseline);
    }
    g_bMaxFlySpeed.wasDriven = false;
    g_bBrakingFlying.wasDriven = false;
    g_bCheatFlying.wasDriven = false;
    g_fly = FlyRuntime{};
}

void clear_local_locked() {
    restore_name_spoof_locked();
    stop_fly_locked();
    restore_root_scale_locked();
    restore_playspace_locked();
    restore_enemy_states_locked();
    // Restore captured gun/magazine baselines before dropping their caches.
    restore_gun_baseline_locked();
    g_localPc = g_localPawn = g_moveComp = g_camMgr = 0;
    g_healthComp = g_localPs = g_rightCtrl = g_leftCtrl = g_headCam = g_rootComp = 0;
    g_vignetteComp = 0;
    g_gameState = 0;
    g_gameMode = 0;
    clear_bindings_locked();
    g_espTargets.clear();
    g_aimPoints.clear();
    g_aimActors.clear();
    g_aimActorPtrs.clear();
    g_aimSweepCursor = 0;
    g_nextAimScanTick = 0;
    g_bulletCache.clear();
    g_bulletSweepCursor = 0;
    g_nextBulletScanTick = 0;
    g_bulletSeen = g_bulletOwned = g_bulletAimed = 0;
    g_bulletGunCls.clear();
    g_bulletShooterCls.clear();
    g_bulletLocalShooterCls.clear();
    g_bulletClassCache.clear();
    g_projVelOffCache.clear();
    g_projGravityOffCache.clear();
    g_gunClsKindCache.clear();
    g_actionClassCache.clear();
    g_localTeam = LocalTeamCache{};
    g_staticsCdo = 0;
    g_lastMagCapacity = 0;
    g_heldGunMissTick = 0;
    g_heldItem = g_heldGun = 0;
    g_gunBase = GunBaseline{};
    g_camValid = false;
    g_localSummary = "local player not resolved";
    g_dumpedLocalProps = false;
}

// Reads a 2-byte TCHAR Unreal FString (live Pavlov build) into an ASCII string.
bool read_fstring_locked(uintptr_t addr, std::string& out) {
    std::vector<u16> chars;
    i32 num = 0, max = 0;
    if (!read_fstring_utf16_locked(addr, chars, num, max)) return false;
    std::string s;
    const i32 n = std::max<i32>(0, std::min<i32>(num - 1, i32(chars.size())));
    for (i32 i = 0; i < n; ++i) {
        const u16 ch = chars[size_t(i)];
        if (!ch) break;
        if (ch >= 0x20 && ch < 0x7f) s.push_back(char(ch));
        else if (ch == '\t') s.push_back(' ');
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
        capture_float_binding_locked(g_moveComp, "GroundFriction", g_bGroundFriction, "movement_friction");
        capture_float_binding_locked(g_moveComp, "BrakingFrictionFactor", g_bBraking, "movement_friction");
        capture_float_binding_locked(g_moveComp, "MaxStepHeight", g_bStepHeight, "movement_stepheight");
        capture_float_binding_locked(g_moveComp, "BrakingDecelerationWalking", g_bInstantStop,
                                     "movement_instantstop");
        capture_float_binding_locked(g_moveComp, "MaxAcceleration", g_bAccel, "movement_accel");
        capture_float_binding_locked(g_moveComp, "WalkableFloorAngle", g_bWalkableAngle, "movement_steepslopes");
        capture_float_binding_locked(g_moveComp, "WalkableFloorZ", g_bWalkableZ, "movement_steepslopes");
        capture_float_binding_locked(g_moveComp, "FallingLateralFriction", g_bFallingFriction,
                                     "movement_airmomentum");
        capture_float_binding_locked(g_moveComp, "BrakingDecelerationFalling", g_bBrakingFalling,
                                     "movement_airmomentum");
        capture_float_binding_locked(g_moveComp, "MaxFlySpeed", g_bMaxFlySpeed, "movement_fly");
        capture_float_binding_locked(g_moveComp, "BrakingDecelerationFlying", g_bBrakingFlying, "movement_fly");
        capture_float_binding_locked(g_moveComp, "ADSSpeedMultiplier", g_bADSSpeed, "movement_adsspeed");
        capture_float_binding_locked(g_moveComp, "SprintAccelerationMultiplier", g_bSprintAccel,
                                     "movement_sprintaccel");
        capture_float_binding_locked(g_moveComp, "CrouchedHalfHeight", g_bCrouchedHalfHeight,
                                     "movement_crouchheight");
        capture_float_binding_locked(g_moveComp, "AirControlBoostMultiplier", g_bAirControlBoost,
                                     "movement_aircontrolboost");
        capture_bool_binding_locked(g_moveComp, "bApplyFallDamage", g_bApplyFallDamage, "movement_nofalldamage");
        capture_float_binding_locked(g_moveComp, "FallDamage", g_bFallDamage, "movement_nofalldamage");
        capture_float_binding_locked(g_moveComp, "JumpZVelocity", g_bJumpZ, "movement_jumpheight");
        capture_bool_binding_locked(g_moveComp, "bCheatFlying", g_bCheatFlying, "movement_fly");
        FieldInfo vel;
        if (find_property_locked(obj_class_locked(g_moveComp), "Velocity", vel) &&
            vel.className == "StructProperty") {
            g_fVelocity = vel;
            g_hasVelocity = true;
        }
    }
    if (g_healthComp && obj_valid_locked(g_healthComp)) {
        capture_float_binding_locked(g_healthComp, "Health", g_bHealth, "player_godmode");
        capture_float_binding_locked(g_healthComp, "MaxHealth", g_bMaxHealth, "player_maxhealth");
        capture_bool_binding_locked(g_healthComp, "bDead", g_bHealthDead, "player_godmode");
        capture_float_binding_locked(g_healthComp, "DamageMultiplier", g_bDamageMul, "player_godmode");
    }
    if (g_localPawn && obj_valid_locked(g_localPawn)) {
        capture_bool_binding_locked(g_localPawn, "bInvulnerable", g_bInvul, "player_godmode");
        capture_int_binding_locked(g_localPawn, "Armour", g_bArmour, "player_infinitearmor");
        capture_int_binding_locked(g_localPawn, "HelmetArmour", g_bHelmet, "player_infinitearmor");
        capture_float_binding_locked(g_localPawn, "SlowMultiplier", g_bSlowMul, "player_noslow");
        capture_float_binding_locked(g_localPawn, "MaxSlowDuration", g_bMaxSlow, "player_noslow");
        capture_float_binding_locked(g_localPawn, "HitSlowDuration", g_bHitSlow, "player_noslow");
        capture_bool_binding_locked(g_localPawn, "bCameraClipProtectionEnabled", g_bCamClipProtect,
                                    "player_cameraclip");
        capture_bool_binding_locked(g_localPawn, "bCameraClip", g_bVRPawnCamClip, "player_cameraclip");
        capture_bool_binding_locked(g_localPawn, "bOOBEnabled", g_bOOBEnabled, "player_oob");
        capture_bool_binding_locked(g_localPawn, "bUnderPlaySpaceExploit", g_bUnderPlaySpaceExploit, "player_oob");
        capture_float_binding_locked(g_localPawn, "PlaySpaceExploitKillDelay", g_bPlaySpaceKillDelay, "player_oob");
        capture_float_binding_locked(g_localPawn, "SpawnProtectionDuration", g_bSpawnProt, "player_spawnprotect");
        capture_float_binding_locked(g_localPawn, "FootStepInterval", g_bFootstepInterval, "player_silentsteps");
        capture_float_binding_locked(g_localPawn, "MinFootStepInterval", g_bMinFootstepInterval, "player_silentsteps");
        capture_float_binding_locked(g_localPawn, "HeightOffsetScale", g_bHeightOffset, "player_heightoffset");
        capture_float_binding_locked(g_localPawn, "TeleportFadeDuration", g_bTeleportFade, "player_teleportfade");
        capture_int_binding_locked(g_localPawn, "JumpMaxCount", g_bJumpMax, "movement_multijump");
    }
    if (g_vignetteComp && obj_valid_locked(g_vignetteComp)) {
        capture_float_binding_locked(g_vignetteComp, "IntensityMultiplier", g_bVignetteMul, "player_vignette");
        capture_float_binding_locked(g_vignetteComp, "Intensity", g_bVignetteIntensity, "player_vignette");
        capture_float_binding_locked(g_vignetteComp, "TargetIntensity", g_bVignetteTarget, "player_vignette");
    }
    if (g_localPs && obj_valid_locked(g_localPs)) {
        capture_int_binding_locked(g_localPs, "Cash", g_bCash, "player_infinitecash");
        capture_int_binding_locked(g_localPs, "RespawnCountdown", g_bRespawn, "player_instantrespawn");
        capture_bool_binding_locked(g_localPs, "bVirtualStock", g_bVirtualStock, "player_virtualstock");
        capture_float_binding_locked(g_localPs, "ExtraRespawnCountdown", g_bRespawnExtra, "player_instantrespawn");
        capture_bool_binding_locked(g_localPs, "bRightHanded", g_bRightHanded, "player_lefthanded");
    }
    if (g_gameState && obj_valid_locked(g_gameState)) {
        capture_bool_binding_locked(g_gameState, "bNoFallDamage", g_bGameNoFall, "movement_nofalldamage");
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
    // Motion vignette component (optional): suppress local vignette in v0.2.6.
    uintptr_t vig = 0;
    if (read_object_property_locked(bestPawn, "MovementVignette", vig) && obj_valid_locked(vig))
        g_vignetteComp = vig;
    if (!g_vignetteComp) {
        for_each_object_locked([&](uintptr_t obj) {
            if (g_vignetteComp) return;
            u64 outer = 0;
            if (!read_u64(obj + kObjOuterOff, outer) || uintptr_t(outer) != bestPawn) return;
            std::string cn;
            if (!obj_class_name_locked(obj, cn)) return;
            if (cn.find("Vignette") == std::string::npos) return;
            g_vignetteComp = obj;
        });
    }

    // Local PavlovGameState (optional). Used only for locally effective flags
    // such as bNoFallDamage; skip CDO instances named Default__*.
    {
        uintptr_t gs = 0;
        for_each_object_locked([&](uintptr_t obj) {
            if (gs) return;
            const uintptr_t cls = obj_class_locked(obj);
            if (!cls || !is_a_locked(obj, "GameStateBase")) return;
            std::string on;
            if (obj_name_locked(obj, on) && on.rfind("Default__", 0) == 0) return;
            gs = obj;
        });
        if (gs && obj_valid_locked(gs)) g_gameState = gs;
    }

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

bool write_bound_held_locked(uintptr_t targetObj, BoundFloat& b, bool driven, float desired) {
    if (!b.resolved || !targetObj) return false;
    if (driven) {
        if (!std::isfinite(desired)) return b.wasDriven;
        float cur = 0.f;
        if (get_float_field_locked(targetObj, b.field, cur) && std::fabs(cur - desired) < 0.0005f) {
            b.wasDriven = true;
            b.last = cur;
            return true;
        }
        if (set_float_field_locked(targetObj, b.field, desired)) {
            b.wasDriven = true;
            b.last = desired;
            return true;
        }
        return b.wasDriven;
    }
    if (b.wasDriven) {
        // Release: restore the captured baseline only if the field still holds
        // the last value we wrote; if the game/player changed it meanwhile,
        // leave their value alone.
        float cur = 0.f;
        if (get_float_field_locked(targetObj, b.field, cur) && std::fabs(cur - b.last) < 0.0005f)
            set_float_field_locked(targetObj, b.field, b.baseline);
        b.wasDriven = false;
    }
    return false;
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
        i32 cur = 0;
        if (read_i32(targetObj + b.field.offset, cur) && cur == b.last)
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
            b.last = want;
            return;
        }
        if (write_u8(targetObj + b.field.offset, want)) {
            b.wasDriven = true;
            b.last = want;
        }
    } else if (b.wasDriven) {
        u8 cur = 0;
        if (read_val<u8>(targetObj + b.field.offset, cur, false) && cur == b.last) {
            write_u8(targetObj + b.field.offset, b.baseline);
            b.last = b.baseline;
        }
        b.wasDriven = false;
    }
}

bool any_driven_locked() {
    return g_bWalk.wasDriven || g_bCrouch.wasDriven || g_bGravity.wasDriven || g_bAirControl.wasDriven ||
           g_bGroundFriction.wasDriven || g_bBraking.wasDriven || g_bFov.wasDriven || g_bHealth.wasDriven ||
           g_bDamageMul.wasDriven || g_bSprintMul.wasDriven || g_bStepHeight.wasDriven ||
           g_bInstantStop.wasDriven || g_bAccel.wasDriven || g_bWalkableAngle.wasDriven ||
           g_bWalkableZ.wasDriven || g_bFallingFriction.wasDriven || g_bBrakingFalling.wasDriven ||
           g_bSlowMul.wasDriven || g_bMaxSlow.wasDriven || g_bHitSlow.wasDriven ||
           g_bArmour.wasDriven || g_bHelmet.wasDriven ||
           g_bCash.wasDriven || g_bInvul.wasDriven || g_bHealthDead.wasDriven || g_bRespawn.wasDriven ||
           g_bRespawnExtra.wasDriven || g_bFallDamage.wasDriven ||
           g_bMaxFlySpeed.wasDriven || g_bBrakingFlying.wasDriven || g_bMaxHealth.wasDriven ||
           g_bJumpZ.wasDriven || g_bJumpMax.wasDriven ||
           g_bHeightOffset.wasDriven || g_bTeleportFade.wasDriven || g_bRightHanded.wasDriven ||
           g_bApplyFallDamage.wasDriven || g_bGameNoFall.wasDriven || g_bADSSpeed.wasDriven ||
           g_bSprintAccel.wasDriven || g_bCheatFlying.wasDriven ||
           g_bCamClipProtect.wasDriven || g_bVRPawnCamClip.wasDriven || g_bOOBEnabled.wasDriven ||
           g_bUnderPlaySpaceExploit.wasDriven || g_bPlaySpaceKillDelay.wasDriven ||
           g_bVirtualStock.wasDriven || g_rootScale.driven || g_playSpace.driven ||
           g_bVignetteMul.wasDriven || g_bVignetteIntensity.wasDriven || g_bVignetteTarget.wasDriven ||
           g_bSpawnProt.wasDriven || g_bFootstepInterval.wasDriven || g_bMinFootstepInterval.wasDriven ||
           g_bCrouchedHalfHeight.wasDriven || g_bAirControlBoost.wasDriven ||
           !g_enemyStates.empty() || g_fly.active || gun_any_driven_locked();
}

int active_mod_count_locked();

bool bound_mod_active_locked() {
    if (any_driven_locked()) return true;
    if (active_mod_count_locked() > 0) return true;
    if (g_bWalk.resolved && slider_mul_locked("movement_speed", 1.0f) != 1.0f) return true;
    if (g_bCrouch.resolved && slider_mul_locked("movement_crouch", 1.0f) != 1.0f) return true;
    if (g_bGravity.resolved && (gravity_mul_locked() != 1.0f || toggle_locked("movement_fly"))) return true;
    if (g_bAirControl.resolved && toggle_locked("movement_aircontrol")) return true;
    if (g_bJumpZ.resolved && std::fabs(slider_value_locked("movement_jumpheight", 1.f) - 1.f) > 0.001f)
        return true;
    if (g_bJumpMax.resolved) {
        const ModState* jm = state_locked("movement_multijump");
        if (jm && jm->cycle != 0) return true;
    }
    const int frictionMode = friction_mode_locked();
    if (g_bGroundFriction.resolved && frictionMode != 0) return true;
    if (g_bBraking.resolved && frictionMode == 2) return true;
    if (g_bAccel.resolved && slider_mul_locked("movement_accel", 1.0f) != 1.0f) return true;
    if (g_bADSSpeed.resolved && slider_mul_locked("movement_adsspeed", 1.0f) != 1.0f) return true;
    if (g_bSprintAccel.resolved && slider_mul_locked("movement_sprintaccel", 1.0f) != 1.0f) return true;
    if ((g_bApplyFallDamage.resolved || g_bGameNoFall.resolved || g_bFallDamage.resolved) &&
        toggle_locked("movement_nofalldamage"))
        return true;
    if ((g_bWalkableAngle.resolved || g_bWalkableZ.resolved) && toggle_locked("movement_steepslopes")) return true;
    if ((g_bFallingFriction.resolved || g_bBrakingFalling.resolved) && toggle_locked("movement_airmomentum"))
        return true;
    if ((g_bSlowMul.resolved || g_bMaxSlow.resolved || g_bHitSlow.resolved) && toggle_locked("player_noslow"))
        return true;
    if ((g_bCamClipProtect.resolved || g_bVRPawnCamClip.resolved) && toggle_locked("player_cameraclip"))
        return true;
    if (g_playSpace.captured && slider_mul_locked("player_playspace", 1.0f) != 1.0f) return true;
    if ((g_bOOBEnabled.resolved || g_bUnderPlaySpaceExploit.resolved || g_bPlaySpaceKillDelay.resolved) &&
        toggle_locked("player_oob"))
        return true;
    if (g_bVirtualStock.resolved && toggle_locked("player_virtualstock")) return true;
    if (g_bVignetteMul.resolved && toggle_locked("player_vignette")) return true;
    if (g_bSpawnProt.resolved &&
        std::fabs(std::clamp(slider_value_locked("player_spawnprotect", 5.f), 0.f, 60.f) - 5.f) > 0.001f)
        return true;
    if ((g_bFootstepInterval.resolved || g_bMinFootstepInterval.resolved) && toggle_locked("player_silentsteps"))
        return true;
    if ((g_bFootstepInterval.resolved || g_bMinFootstepInterval.resolved) &&
        std::fabs(slider_value_locked("player_footsteprate", 1.f) - 1.f) > 0.001f)
        return true;
    if (g_bFallDamage.resolved &&
        std::fabs(slider_value_locked("player_falldamagescale", 1.f) - 1.f) > 0.001f)
        return true;
    if (g_bHealth.resolved && std::fabs(slider_value_locked("player_healthregen", 0.f)) > 0.01f) return true;
    if (g_bMaxHealth.resolved && std::fabs(slider_value_locked("player_maxhealth", 1.f) - 1.f) > 0.001f)
        return true;
    if (g_bDamageMul.resolved && std::fabs(slider_value_locked("player_damagetaken", 1.f) - 1.f) > 0.001f)
        return true;
    if ((g_bArmour.resolved || g_bHelmet.resolved) &&
        slider_value_locked("player_armorregenspd", 0.f) > 0.01f)
        return true;
    if (g_bVignetteMul.resolved && std::fabs(slider_value_locked("player_vignettescale", 1.f) - 1.f) > 0.001f)
        return true;
    if (g_bHeightOffset.resolved && std::fabs(slider_value_locked("player_heightoffset", 1.f) - 1.f) > 0.001f)
        return true;
    if (g_bTeleportFade.resolved && std::fabs(slider_value_locked("player_teleportfade", 1.f) - 1.f) > 0.001f)
        return true;
    if (g_bRightHanded.resolved && toggle_locked("player_lefthanded")) return true;
    if (g_bCrouchedHalfHeight.resolved &&
        std::fabs(std::clamp(slider_mul_locked("movement_crouchheight", 1.f), 0.5f, 2.f) - 1.f) > 0.001f)
        return true;
    if (g_bAirControlBoost.resolved &&
        std::fabs(std::clamp(slider_mul_locked("movement_aircontrolboost", 1.f), 1.f, 5.f) - 1.f) > 0.001f)
        return true;
    if (toggle_locked("op_rage") || toggle_locked("op_onehp") ||
        toggle_locked("op_freeze") || toggle_locked("op_enemyarmor") ||
        slider_mul_locked("op_enemygrav", 1.0f) != 1.0f ||
        slider_mul_locked("op_enemysize", 1.0f) != 1.0f ||
        slider_mul_locked("op_enemyspeed", 1.0f) != 1.0f)
        return true;
    if (g_rootScale.captured && slider_mul_locked("op_bodyscale", 1.0f) != 1.0f) return true;
    if (g_bFov.resolved) {
        const ModState* fs = state_locked("visuals_fov");
        const float defFov = (fs && fs->defInit) ? fs->defValue : 90.f;
        const float fov = (fs && std::isfinite(fs->value)) ? std::clamp(fs->value, 1.f, 179.f) : defFov;
        if (std::fabs(fov - defFov) > 0.05f) return true;
    }
    if (g_nameSpoof.applied || g_nameSpoof.captured) return true;
    {
        const ModState* ns = state_locked("player_namespoof");
        if (ns && ns->defInit && ns->cycle != 0) return true;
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
    if (g_bAccel.resolved) ++n;
    if (g_bMaxFlySpeed.resolved) ++n;
    if (g_bBrakingFlying.resolved) ++n;
    if (g_bApplyFallDamage.resolved) ++n;
    if (g_bFallDamage.resolved) ++n;
    if (g_bGameNoFall.resolved) ++n;
    if (g_bADSSpeed.resolved) ++n;
    if (g_bSprintAccel.resolved) ++n;
    if (g_bWalkableAngle.resolved) ++n;
    if (g_bWalkableZ.resolved) ++n;
    if (g_bFallingFriction.resolved) ++n;
    if (g_bBrakingFalling.resolved) ++n;
    if (g_bCrouchedHalfHeight.resolved) ++n;
    if (g_bAirControlBoost.resolved) ++n;
    if (g_bJumpZ.resolved) ++n;
    if (g_bJumpMax.resolved) ++n;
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

bool read_component_transform_scale_locked(uintptr_t comp, double t[3], double q[4], double sc[3]) {
    if (!comp || !obj_valid_locked(comp)) return false;
    const uintptr_t base = comp + kComponentToWorldOff;
    if (!readable_fast(base, kTransformScaleOff + sizeof(double) * 3)) return false;
    double rq[4], rt[3], rs[3];
    if (!read_mem(base + kTransformQuatOff, rq, sizeof(rq))) return false;
    if (!read_mem(base + kTransformTransOff, rt, sizeof(rt))) return false;
    if (!read_mem(base + kTransformScaleOff, rs, sizeof(rs))) return false;
    const double qn = rq[0] * rq[0] + rq[1] * rq[1] + rq[2] * rq[2] + rq[3] * rq[3];
    if (!(qn > 0.80 && qn < 1.20)) return false;
    const double qInv = 1.0 / std::sqrt(qn);
    for (int i = 0; i < 4; ++i) {
        if (!std::isfinite(rq[i])) return false;
        q[i] = rq[i] * qInv;
    }
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(rt[i]) || std::fabs(rt[i]) > 1e8) return false;
        if (!std::isfinite(rs[i])) return false;
        t[i] = rt[i];
        if (sc) sc[i] = rs[i];
    }
    const double s = std::fabs(rs[0]) + std::fabs(rs[1]) + std::fabs(rs[2]);
    if (s < 0.01 || s > 1e4) return false;
    return true;
}

bool read_component_transform_locked(uintptr_t comp, double t[3], double q[4]) {
    return read_component_transform_scale_locked(comp, t, q, nullptr);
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

void local_look_basis_locked(double fwd[3], double right[3]) {
    double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1};
    fwd[0] = 1.0;
    fwd[1] = 0.0;
    fwd[2] = 0.0;
    bool ok = false;
    if (g_headCam && read_component_transform_locked(g_headCam, t, q)) ok = true;
    if (!ok && g_rootComp && read_component_transform_locked(g_rootComp, t, q)) ok = true;
    if (!ok && g_camValid) {
        for (int i = 0; i < 4; ++i) q[i] = g_camQ[i];
        ok = true;
    }
    if (ok) {
        const double ax[3] = {1, 0, 0};
        double f[3] = {0, 0, 0};
        quat_rotate(q, ax, f);
        const double n = std::sqrt(f[0] * f[0] + f[1] * f[1]);
        if (n > 0.02 && std::isfinite(n)) {
            fwd[0] = f[0] / n;
            fwd[1] = f[1] / n;
        }
    }
    right[0] = -fwd[1];
    right[1] = fwd[0];
    right[2] = 0.0;
}

void start_fly_locked() {
    stop_fly_locked();
    g_fly = FlyRuntime{};
    if (!g_moveComp || !obj_valid_locked(g_moveComp)) return;
    const uintptr_t cls = obj_class_locked(g_moveComp);
    FieldInfo f;
    if (find_property_locked(cls, "MovementMode", f) &&
        (f.className == "ByteProperty" || f.className == "EnumProperty")) {
        u8 cur = 0;
        if (read_val<u8>(g_moveComp + size_t(f.offset), cur, false)) {
            g_fly.hasMode = true;
            g_fly.modeOff = f.offset;
            g_fly.savedMode = cur;
        }
    }
    if (find_property_locked(cls, "CustomMovementMode", f) &&
        (f.className == "ByteProperty" || f.className == "EnumProperty")) {
        u8 cur = 0;
        if (read_val<u8>(g_moveComp + size_t(f.offset), cur, false)) {
            g_fly.hasCustom = true;
            g_fly.customOff = f.offset;
            g_fly.savedCustom = cur;
        }
    }
    // Both the movement-mode byte and the double-precision Velocity vector
    // must be resolvable; otherwise writing MaxAcceleration=0 would freeze the
    // pawn instead of flying it. Stay safely inactive and log why.
    if (!g_fly.hasMode || !g_hasVelocity || g_fVelocity.offset < 0) {
        PV_SDK_LOG("fly: unavailable comp=%p hasMode=%d hasVelocity=%d", (void*) g_moveComp,
                   g_fly.hasMode ? 1 : 0, (g_hasVelocity && g_fVelocity.offset >= 0) ? 1 : 0);
        g_fly = FlyRuntime{};
        return;
    }
    g_fly.comp = g_moveComp;
    g_fly.compCls = obj_class_locked(g_moveComp);
    g_fly.active = true;
    // Switch the engine into MOVE_Flying immediately (works while standing on
    // the ground or an object; no need to jump or fall off first).
    const bool modeCalled = set_movement_mode_locked(g_moveComp, kMoveModeFlying, 0);
    PV_SDK_LOG("fly: start comp=%p mode=%u custom=%u hasMode=%d hasCustom=%d setMode=%d", (void*) g_moveComp,
               unsigned(g_fly.savedMode), unsigned(g_fly.savedCustom), g_fly.hasMode ? 1 : 0,
               g_fly.hasCustom ? 1 : 0, modeCalled ? 1 : 0);
}

void update_fly_locked(bool wantFly) {
    if (!wantFly) {
        if (g_fly.active) stop_fly_locked();
        return;
    }
    if (!g_moveComp || !obj_valid_locked(g_moveComp)) {
        if (g_fly.active) stop_fly_locked();
        return;
    }
    if (g_fly.active && g_fly.comp != g_moveComp) stop_fly_locked();
    if (!g_fly.active) start_fly_locked();
    if (!g_fly.active) return;

    const uintptr_t comp = g_moveComp;
    // Keep the engine in MOVE_Flying. If the game switches mode (landing,
    // vehicle, respawn), re-issue SetMovementMode via ProcessEvent (throttled)
    // and keep the raw byte write as a safe fallback.
    u8 curMode = kMoveModeFlying;
    if (g_fly.hasMode && g_fly.modeOff >= 0) read_val<u8>(comp + size_t(g_fly.modeOff), curMode, false);
    if (curMode != kMoveModeFlying && g_ticks.load() >= g_fly.nextModeRetryTick) {
        g_fly.nextModeRetryTick = g_ticks.load() + 12u;
        set_movement_mode_locked(comp, kMoveModeFlying, 0);
    }
    if (g_fly.hasMode) write_u8(comp + size_t(g_fly.modeOff), kMoveModeFlying);
    if (g_fly.hasCustom) write_u8(comp + size_t(g_fly.customOff), 0);
    if (g_bCheatFlying.resolved) write_bool_held_locked(comp, g_bCheatFlying, true, true);

    const float speedM = std::clamp(slider_value_locked("movement_flyspeed", 8.f), 1.f, 30.f);
    const float speedCms = speedM * 100.f;
    if (g_bMaxFlySpeed.resolved) write_bound_held_locked(comp, g_bMaxFlySpeed, true, speedCms);
    if (g_bBrakingFlying.resolved)
        write_bound_held_locked(comp, g_bBrakingFlying, true, 0.f);
    // Zero MaxAcceleration only while flying so the game's own stick/climb
    // acceleration cannot fight the overlay's direct Velocity write.
    if (g_bAccel.resolved) write_f32(comp + size_t(g_bAccel.field.offset), 0.f);

    double vel[3] = {0.0, 0.0, 0.0};
    if (!g_pad.menuOpen && g_hasVelocity && g_fVelocity.offset >= 0) {
        auto deadzone = [](float v) {
            const float d = 0.15f;
            const float a = std::fabs(v);
            if (!std::isfinite(v) || a <= d) return 0.f;
            const float scaled = std::min((a - d) / (1.f - d), 1.f);
            return std::copysign(scaled, v);
        };
        float lx = deadzone(g_pad.lx);
        float ly = deadzone(g_pad.ly);
        const float ry = deadzone(g_pad.ry);
        const float hm = std::sqrt(lx * lx + ly * ly);
        if (hm > 1.f) {
            lx /= hm;
            ly /= hm;
        }
        double fwd[3] = {1.0, 0.0, 0.0}, right[3] = {0.0, 1.0, 0.0};
        local_look_basis_locked(fwd, right);
        vel[0] = (fwd[0] * double(ly) + right[0] * double(lx)) * double(speedCms);
        vel[1] = (fwd[1] * double(ly) + right[1] * double(lx)) * double(speedCms);
        // Right thumbstick Y: up = ascend, down = descend.
        vel[2] = double(ry) * double(speedCms);
    }
    if (g_hasVelocity && g_fVelocity.offset >= 0)
        write_mem_doubles(comp + size_t(g_fVelocity.offset), vel);
}

[[maybe_unused]] bool project_point_locked(const double camT[3], const double camQ[4], const double p[3], float& sx,
                                           float& sy, float& distM) {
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

bool item_is_gun_locked(uintptr_t obj) {
    return obj && obj_valid_locked(obj) && is_a_locked(obj, "VRGun");
}

uintptr_t item_from_controller_locked(uintptr_t ctrl) {
    if (!ctrl || !obj_valid_locked(ctrl)) return 0;
    // VRItemController.Pickup is the authoritative held-item pointer in
    // Pavlov. VRController.Grabbed is the generic base-class slot, so probe
    // Pickup first and retain Grabbed only as a fallback.
    uintptr_t p = 0;
    if (read_object_property_locked(ctrl, "Pickup", p) && p && obj_valid_locked(p)) return p;
    p = 0;
    if (read_object_property_locked(ctrl, "Grabbed", p) && p && obj_valid_locked(p)) return p;
    return 0;
}

uintptr_t gun_from_item_locked(uintptr_t item) {
    if (!item || !obj_valid_locked(item)) return 0;
    // Validate through the reflected class chain (VRGun and all Blueprint
    // subclasses such as RL_PIAT_C / RL_PanzerSchreck_C / RL_M1A1_C). Matching
    // the string "Gun" in class names could accept components/state objects.
    if (item_is_gun_locked(item)) return item;
    uintptr_t gun = 0;
    if (read_object_property_locked(item, "Gun", gun) && item_is_gun_locked(gun)) return gun;
    return 0;
}

bool pointer_is_local_actor_locked(uintptr_t p) {
    return p && (p == g_localPawn || p == g_localPc || p == g_rightCtrl || p == g_leftCtrl ||
                 p == g_localPs || p == g_healthComp);
}

uintptr_t gun_from_controller_locked(uintptr_t ctrl) {
    if (!ctrl || !obj_valid_locked(ctrl)) return 0;
    // Probe both controller slots: VRItemController.Pickup is the primary held
    // item, while VRController.Grabbed can hold the gun or a sub-item (magazine
    // or attachment) whose Gun property points back to the firearm.
    for (const char* prop : {"Pickup", "Grabbed"}) {
        uintptr_t it = 0;
        if (!read_object_property_locked(ctrl, prop, it) || !it || !obj_valid_locked(it)) continue;
        if (item_is_gun_locked(it)) return it;
        const uintptr_t g = gun_from_item_locked(it);
        if (g) return g;
    }
    return 0;
}

bool gun_is_locally_held_locked(uintptr_t gun) {
    if (!item_is_gun_locked(gun)) return false;
    for (uintptr_t ctrl : {g_rightCtrl, g_leftCtrl}) {
        if (!ctrl || !obj_valid_locked(ctrl)) continue;
        for (const char* prop : {"Pickup", "Grabbed"}) {
            uintptr_t it = 0;
            if (read_object_property_locked(ctrl, prop, it) && it == gun) return true;
        }
    }
    // Cached fallback while controller pointers briefly flicker: accept the
    // gun's own controller/parent/owner links only when they point at local
    // objects. Dropping or holstering clears these links.
    for (const char* prop : {"Controller", "LastReceviedController"}) {
        uintptr_t v = 0;
        if (read_object_property_locked(gun, prop, v) &&
            (v == g_rightCtrl || v == g_leftCtrl || v == g_localPawn || v == g_localPc))
            return true;
    }
    for (const char* prop : {"Parent", "Owner", "Instigator"}) {
        uintptr_t v = 0;
        if (read_object_property_locked(gun, prop, v) && pointer_is_local_actor_locked(v)) return true;
    }
    return false;
}

bool magazine_held_by_controller_locked(uintptr_t gun, uintptr_t& out) {
    out = 0;
    for (uintptr_t ctrl : {g_rightCtrl, g_leftCtrl}) {
        if (!ctrl || !obj_valid_locked(ctrl)) continue;
        for (const char* prop : {"Pickup", "Grabbed"}) {
            uintptr_t it = 0;
            if (!read_object_property_locked(ctrl, prop, it) || !it || !obj_valid_locked(it)) continue;
            if (class_is_a_locked(obj_class_locked(it), "VRMagazine")) {
                uintptr_t mg = 0;
                if (read_object_property_locked(it, "Gun", mg) && mg == gun) {
                    out = it;
                    return true;
                }
            }
        }
    }
    return false;
}

uintptr_t find_held_gun_locked(bool allowScan) {
    // 1. Authoritative controller slots, right hand first. Handles Pickup
    // pointing directly at the VRGun or at a child item carrying Gun, and
    // falls back to Grabbed when Pickup holds something else.
    for (uintptr_t ctrl : {g_rightCtrl, g_leftCtrl}) {
        const uintptr_t g = gun_from_controller_locked(ctrl);
        if (g) return g;
    }
    // 2. Sticky held gun: keep the last valid VRGun while it still exists as
    // a VRGun so transient pickup/reload link changes do not drop ammo, recoil
    // or other held-gun modifiers mid-round. If the ownership links stay gone
    // for a few seconds (holstered/dropped), release it.
    if (g_heldGun) {
        if (!obj_valid_locked(g_heldGun) || !gun_class_is_gun_locked(obj_class_locked(g_heldGun))) {
            g_heldGun = 0;
            g_heldGunMissTick = 0;
        } else if (gun_is_locally_held_locked(g_heldGun)) {
            g_heldGunMissTick = 0;
            return g_heldGun;
        } else {
            if (!g_heldGunMissTick) g_heldGunMissTick = g_ticks.load();
            if (g_ticks.load() - g_heldGunMissTick < 240u) return g_heldGun;
            if (!allowScan) return g_heldGun;
            g_heldGun = 0;
            g_heldGunMissTick = 0;
        }
    }
    if (!allowScan) return 0;
    // 3. Throttled GObjects fallback for transient pickup transitions. Uses
    // the persistent class -> isGun cache instead of rebuilding a map per scan.
    uintptr_t found = 0;
    for_each_object_locked([&](uintptr_t obj) {
        if (found) return;
        if (!obj_valid_locked(obj)) return;
        const uintptr_t cls = obj_class_locked(obj);
        if (!gun_class_is_gun_locked(cls)) return;
        std::string on;
        if (obj_name_locked(obj, on) && on.rfind("Default__", 0) == 0) return;
        if (gun_is_locally_held_locked(obj)) found = obj;
    });
    if (found) g_heldGun = found;
    return found;
}

void clear_mag_baseline_fields_locked() {
    g_gunBase.magDriven = false;
    g_gunBase.magReloadDriven = false;
    g_gunBase.magEjectDriven = false;
    g_gunBase.easyMagDriven = false;
    g_gunBase.magSlapDriven = false;
    g_gunBase.magSlapSensDriven = false;
    g_gunBase.fullMergeDriven = false;
    g_gunBase.pocketMagDriven = false;
    g_gunBase.maxBullets = 0;
    g_gunBase.insertTime = 0.f;
    g_gunBase.magSlideTime = 0.f;
    g_gunBase.noInsertDelay = 0.f;
    g_gunBase.magEjectMultiplier = 1.f;
    g_gunBase.easyMagSlide = 0;
    g_gunBase.allowMagSlap = 0;
    g_gunBase.slapReinsertTime = 0.15f;
    g_gunBase.slapVelocityThreshold = 90.f;
    g_gunBase.slapForwardThreshold = 0.68f;
    g_gunBase.forceFullMerge = 0;
    g_gunBase.mergeAmmoCount = 0;
    g_gunBase.magCanBePocketed = 0;
}

void restore_mag_baseline_locked() {
    if (mag_baseline_valid_locked()) {
        const uintptr_t mag = g_gunBase.mag;
        const uintptr_t mcls = obj_class_locked(mag);
        FieldInfo fi;
        auto restoreMagFloat = [&](const char* name, bool driven, float v) {
            if (driven && find_property_locked(mcls, name, fi) && fi.className == "FloatProperty")
                write_f32(mag + fi.offset, v);
        };
        auto restoreMagBool = [&](const char* name, bool driven, u8 v) {
            if (driven && find_property_locked(mcls, name, fi) && fi.className == "BoolProperty")
                write_u8(mag + fi.offset, v);
        };
        if (g_gunBase.magDriven && find_property_locked(mcls, "MaxBullets", fi) &&
            fi.className == "IntProperty")
            write_i32(mag + fi.offset, g_gunBase.maxBullets);
        restoreMagFloat("InsertTime", g_gunBase.magReloadDriven, g_gunBase.insertTime);
        restoreMagFloat("MagSlideTime", g_gunBase.magReloadDriven, g_gunBase.magSlideTime);
        restoreMagFloat("NoInsertDelay", g_gunBase.magReloadDriven, g_gunBase.noInsertDelay);
        restoreMagFloat("MagEjectMultiplier", g_gunBase.magEjectDriven, g_gunBase.magEjectMultiplier);
        restoreMagBool("bEasyMagSlide", g_gunBase.easyMagDriven, g_gunBase.easyMagSlide);
        restoreMagBool("bAllowMagSlap", g_gunBase.magSlapDriven, g_gunBase.allowMagSlap);
        restoreMagFloat("SlapReinsertTime", g_gunBase.magSlapDriven, g_gunBase.slapReinsertTime);
        restoreMagFloat("SlapVelocityThreshold", g_gunBase.magSlapSensDriven, g_gunBase.slapVelocityThreshold);
        restoreMagFloat("SlapForwardThreshold", g_gunBase.magSlapSensDriven, g_gunBase.slapForwardThreshold);
        restoreMagBool("bForceFullMerge", g_gunBase.fullMergeDriven, g_gunBase.forceFullMerge);
        restoreMagBool("bMergeAmmoCount", g_gunBase.fullMergeDriven, g_gunBase.mergeAmmoCount);
        restoreMagBool("bCanBePocketed", g_gunBase.pocketMagDriven, g_gunBase.magCanBePocketed);
    }
    g_gunBase.mag = 0;
    g_gunBase.magCls = 0;
    clear_mag_baseline_fields_locked();
}

void capture_mag_baseline_locked(uintptr_t mag) {
    clear_mag_baseline_fields_locked();
    g_gunBase.mag = 0;
    g_gunBase.magCls = 0;
    if (!mag || !obj_valid_locked(mag)) return;
    g_gunBase.mag = mag;
    const uintptr_t mcls = obj_class_locked(mag);
    g_gunBase.magCls = mcls;
    FieldInfo fi;
    auto readMagFloat = [&](const char* name, float& out) {
        if (find_property_locked(mcls, name, fi) && fi.className == "FloatProperty")
            read_val(mag + fi.offset, out, false);
    };
    auto readMagBool = [&](const char* name, u8& out) {
        if (find_property_locked(mcls, name, fi) && fi.className == "BoolProperty")
            read_val<u8>(mag + fi.offset, out, false);
    };
    if (find_property_locked(mcls, "MaxBullets", fi) && fi.className == "IntProperty")
        read_i32(mag + fi.offset, g_gunBase.maxBullets);
    readMagFloat("InsertTime", g_gunBase.insertTime);
    readMagFloat("MagSlideTime", g_gunBase.magSlideTime);
    readMagFloat("NoInsertDelay", g_gunBase.noInsertDelay);
    readMagFloat("MagEjectMultiplier", g_gunBase.magEjectMultiplier);
    readMagBool("bEasyMagSlide", g_gunBase.easyMagSlide);
    readMagBool("bAllowMagSlap", g_gunBase.allowMagSlap);
    readMagFloat("SlapReinsertTime", g_gunBase.slapReinsertTime);
    readMagFloat("SlapVelocityThreshold", g_gunBase.slapVelocityThreshold);
    readMagFloat("SlapForwardThreshold", g_gunBase.slapForwardThreshold);
    readMagBool("bForceFullMerge", g_gunBase.forceFullMerge);
    readMagBool("bMergeAmmoCount", g_gunBase.mergeAmmoCount);
    readMagBool("bCanBePocketed", g_gunBase.magCanBePocketed);
}

void restore_gun_baseline_locked() {
    if (gun_baseline_valid_locked()) {
        const uintptr_t gun = g_gunBase.gun;
        const uintptr_t cls = obj_class_locked(gun);
        FieldInfo fi;
        auto restoreFloat = [&](const char* name, bool driven, float v) {
            if (driven && find_property_locked(cls, name, fi) && fi.className == "FloatProperty")
                write_f32(gun + fi.offset, v);
        };
        auto restoreBool = [&](const char* name, bool driven, u8 v) {
            if (driven && find_property_locked(cls, name, fi) && fi.className == "BoolProperty")
                write_u8(gun + fi.offset, v);
        };
        if (g_gunBase.recoilTransientDriven) {
            restoreFloat("Recoil", true, g_gunBase.recoil);
            restoreFloat("DynamicPivotRecoil", true, g_gunBase.pivotRecoil);
        }
        restoreFloat("RecoilMul", g_gunBase.recoilMulDriven, g_gunBase.recoilMul);
        if (g_gunBase.spreadDriven) {
            restoreFloat("BulletSpraySpread", true, g_gunBase.spread);
            restoreFloat("EvenSpread", true, g_gunBase.evenSpread);
        }
        restoreFloat("FireRate", g_gunBase.fireRateDriven, g_gunBase.fireRate);
        restoreFloat("FireDelay", g_gunBase.fireDelayDriven, g_gunBase.fireDelay);
        restoreFloat("FireThreashold", g_gunBase.thresholdDriven, g_gunBase.fireThreshold);
        restoreFloat("ReloadCooldown", g_gunBase.reloadDriven, g_gunBase.reloadCooldown);
        restoreFloat("ManualReloadCooldown", g_gunBase.reloadDriven, g_gunBase.manualReloadCooldown);
        if (g_gunBase.kickDriven) {
            restoreFloat("RecoilAngleMul", true, g_gunBase.recoilAngleMul);
            restoreFloat("RecoilAngleLateralMul", true, g_gunBase.recoilAngleLateralMul);
            restoreFloat("RecoilTraslationMul", true, g_gunBase.recoilTranslatMul);
            restoreFloat("PivotRecoilMul", true, g_gunBase.pivotRecoilMul);
            restoreFloat("PivotRecoilLateralMul", true, g_gunBase.pivotRecoilLateralMul);
            restoreFloat("RecoilCurveScale", true, g_gunBase.recoilCurveScale);
        }
        if (g_gunBase.boltDriven) {
            restoreFloat("BoltReleaseCooldown", true, g_gunBase.boltReleaseCooldown);
            restoreFloat("SlideReleaseTime", true, g_gunBase.slideReleaseTime);
        }
        restoreFloat("MuzzleFlashScale", g_gunBase.muzzleDriven, g_gunBase.muzzleFlashScale);
        if (g_gunBase.burstDelayDriven) restoreFloat("BurstDelay", true, g_gunBase.burstDelay);
        if (g_gunBase.burstCountDriven && find_property_locked(cls, "BurstCount", fi) &&
            fi.className == "IntProperty")
            write_i32(gun + fi.offset, g_gunBase.burstCount);
        if (g_gunBase.evenSpreadDriven && find_property_locked(cls, "bUseEvenSpread", fi) &&
            fi.className == "BoolProperty")
            write_u8(gun + fi.offset, g_gunBase.useEvenSpread);
        restoreFloat("CounterRecoilDuration", g_gunBase.recoilRecoveryDriven, g_gunBase.counterRecoilDuration);
        restoreFloat("MuzzleFlashDuration", g_gunBase.muzzleDurDriven, g_gunBase.muzzleFlashDuration);
        restoreFloat("RecoilPerBullet", g_gunBase.recoilPerBulletDriven, g_gunBase.recoilPerBullet);
        restoreFloat("RecoilNormalizationRate", g_gunBase.recoilNormDriven, g_gunBase.recoilNormalizationRate);
        restoreFloat("CounterPivotRecoilDuration", g_gunBase.pivotRecoveryDriven,
                     g_gunBase.counterPivotRecoilDuration);
        restoreFloat("CounterRecoilPullback", g_gunBase.recoilPullbackDriven, g_gunBase.counterRecoilPullback);
        restoreFloat("LimitedBulletSpraySpreadMul", g_gunBase.limitedSpreadDriven,
                     g_gunBase.limitedBulletSpraySpreadMul);
        restoreFloat("MagGrabRateMax", g_gunBase.magGrabDriven, g_gunBase.magGrabRateMax);
        restoreBool("bInvertRollRecoil", g_gunBase.invertRollDriven, g_gunBase.invertRollRecoil);
        restoreBool("bTakeBulletOnQuickReload", g_gunBase.quickReloadDriven, g_gunBase.takeBulletOnQuickReload);
        restoreBool("bSkipFirstCock", g_gunBase.cockingDriven, g_gunBase.skipFirstCock);
        restoreBool("bDisableCocking", g_gunBase.cockingDriven, g_gunBase.disableCocking);
        restoreBool("bReloadChamberByMagazine", g_gunBase.magChamberDriven, g_gunBase.reloadChamberByMagazine);
        restoreBool("bChamberOnMagazine", g_gunBase.magChamberDriven, g_gunBase.chamberOnMagazine);
        restoreBool("bCanBePocketed", g_gunBase.pocketGunDriven, g_gunBase.gunCanBePocketed);
    }
    restore_mag_baseline_locked();
    g_gunBase = GunBaseline{};
}

void capture_gun_baseline_locked(uintptr_t gun) {
    g_gunBase = GunBaseline{};
    if (!gun || !obj_valid_locked(gun)) return;
    g_gunBase.gun = gun;
    g_gunBase.gunCls = obj_class_locked(gun);
    g_gunBase.valid = true;
    const uintptr_t cls = obj_class_locked(gun);
    FieldInfo fi;
    auto readFloat = [&](const char* name, float& out) {
        if (find_property_locked(cls, name, fi) && fi.className == "FloatProperty")
            return read_val(gun + fi.offset, out, false);
        return false;
    };
    auto readBool = [&](const char* name, u8& out) {
        if (find_property_locked(cls, name, fi) && fi.className == "BoolProperty")
            return read_val<u8>(gun + fi.offset, out, false);
        return false;
    };
    readFloat("Recoil", g_gunBase.recoil);
    readFloat("DynamicPivotRecoil", g_gunBase.pivotRecoil);
    readFloat("RecoilMul", g_gunBase.recoilMul);
    readFloat("BulletSpraySpread", g_gunBase.spread);
    readFloat("EvenSpread", g_gunBase.evenSpread);
    readFloat("FireRate", g_gunBase.fireRate);
    readFloat("FireDelay", g_gunBase.fireDelay);
    readFloat("FireThreashold", g_gunBase.fireThreshold);
    readFloat("ReloadCooldown", g_gunBase.reloadCooldown);
    readFloat("ManualReloadCooldown", g_gunBase.manualReloadCooldown);
    readFloat("RecoilAngleMul", g_gunBase.recoilAngleMul);
    readFloat("RecoilAngleLateralMul", g_gunBase.recoilAngleLateralMul);
    readFloat("RecoilTraslationMul", g_gunBase.recoilTranslatMul);
    readFloat("PivotRecoilMul", g_gunBase.pivotRecoilMul);
    readFloat("PivotRecoilLateralMul", g_gunBase.pivotRecoilLateralMul);
    readFloat("RecoilCurveScale", g_gunBase.recoilCurveScale);
    readFloat("BoltReleaseCooldown", g_gunBase.boltReleaseCooldown);
    readFloat("SlideReleaseTime", g_gunBase.slideReleaseTime);
    readFloat("MuzzleFlashScale", g_gunBase.muzzleFlashScale);
    if (find_property_locked(cls, "BurstCount", fi) && fi.className == "IntProperty")
        read_i32(gun + fi.offset, g_gunBase.burstCount);
    readFloat("BurstDelay", g_gunBase.burstDelay);
    readBool("bUseEvenSpread", g_gunBase.useEvenSpread);
    readFloat("CounterRecoilDuration", g_gunBase.counterRecoilDuration);
    readBool("bInvertRollRecoil", g_gunBase.invertRollRecoil);
    readBool("bTakeBulletOnQuickReload", g_gunBase.takeBulletOnQuickReload);
    readFloat("MuzzleFlashDuration", g_gunBase.muzzleFlashDuration);
    readFloat("RecoilPerBullet", g_gunBase.recoilPerBullet);
    readFloat("RecoilNormalizationRate", g_gunBase.recoilNormalizationRate);
    readFloat("CounterPivotRecoilDuration", g_gunBase.counterPivotRecoilDuration);
    readFloat("CounterRecoilPullback", g_gunBase.counterRecoilPullback);
    readFloat("LimitedBulletSpraySpreadMul", g_gunBase.limitedBulletSpraySpreadMul);
    readFloat("MagGrabRateMax", g_gunBase.magGrabRateMax);
    readBool("bSkipFirstCock", g_gunBase.skipFirstCock);
    readBool("bDisableCocking", g_gunBase.disableCocking);
    readBool("bReloadChamberByMagazine", g_gunBase.reloadChamberByMagazine);
    readBool("bChamberOnMagazine", g_gunBase.chamberOnMagazine);
    readBool("bCanBePocketed", g_gunBase.gunCanBePocketed);
    uintptr_t mag = 0;
    if (read_object_property_locked(gun, "Magazine", mag) && obj_valid_locked(mag))
        capture_mag_baseline_locked(mag);
}

uintptr_t resolve_gun_magazine_locked(uintptr_t gun) {
    uintptr_t mag = 0;
    if (read_object_property_locked(gun, "Magazine", mag) && obj_valid_locked(mag) &&
        class_is_a_locked(obj_class_locked(mag), "VRMagazine"))
        return mag;
    // Cached magazine from the gun baseline, only while it still points back
    // at this gun (detached/reinserted magazine during a reload).
    if (g_gunBase.mag && same_object_class_locked(g_gunBase.mag, g_gunBase.magCls)) {
        uintptr_t mg = 0;
        if (read_object_property_locked(g_gunBase.mag, "Gun", mg) && mg == gun) return g_gunBase.mag;
    }
    // Magazine currently held in either hand while reloading.
    if (magazine_held_by_controller_locked(gun, mag)) return mag;
    return 0;
}

void apply_ammo_locked(uintptr_t gun) {
    if (!item_is_gun_locked(gun)) return;
    const uintptr_t gcls = obj_class_locked(gun);
    i32 capacity = 0;
    const uintptr_t mag = resolve_gun_magazine_locked(gun);
    if (mag && obj_valid_locked(mag)) {
        const uintptr_t mcls = obj_class_locked(mag);
        FieldInfo bi, mi, ii;
        if (find_property_locked(mcls, "Bullets", bi) && bi.className == "IntProperty") {
            i32 cur = 0, maxB = 0, initB = 0;
            const bool haveCur = read_i32(mag + size_t(bi.offset), cur);
            const bool haveMax = find_property_locked(mcls, "MaxBullets", mi) &&
                                 mi.className == "IntProperty" && read_i32(mag + size_t(mi.offset), maxB);
            const bool haveInit = find_property_locked(mcls, "InitialBullets", ii) &&
                                  ii.className == "IntProperty" && read_i32(mag + size_t(ii.offset), initB);
            const i32 maxCap = std::max(haveMax ? maxB : 0, haveInit ? initB : 0);
            if (haveCur) {
                // Never shrink an oversized magazine: refill to max(current,
                // configured capacity).
                const i32 want = std::max(cur, maxCap);
                if (want > cur) write_i32(mag + size_t(bi.offset), want);
                capacity = std::max(want, 0);
            } else if (maxCap > 0) {
                capacity = maxCap;
            }
        }
    }
    if (capacity > 0) g_lastMagCapacity = std::max(g_lastMagCapacity, capacity);
    if (capacity <= 0) capacity = g_lastMagCapacity > 0 ? g_lastMagCapacity : g_gunBase.maxBullets;
    if (capacity <= 0) capacity = 1;

    uintptr_t st = 0;
    if (read_object_property_locked(gun, "State", st) && obj_valid_locked(st)) {
        const uintptr_t scls = obj_class_locked(st);
        FieldInfo ci, ai, bi;
        const bool haveChamberNum = find_property_locked(scls, "ChamberNum", ci) &&
                                    ci.className == "IntProperty";
        const bool haveActive = find_property_locked(scls, "ActiveChamber", ai) &&
                                ai.className == "ByteProperty";
        const bool haveBullets = find_property_locked(scls, "Bullets", bi) &&
                                 (bi.className == "UInt16Property" || bi.className == "IntProperty");
        i32 chamberNum = 1;
        if (haveChamberNum) {
            if (!read_i32(st + size_t(ci.offset), chamberNum) || chamberNum < 1) {
                chamberNum = 1;
                write_i32(st + size_t(ci.offset), chamberNum);
            }
        }
        chamberNum = std::clamp(chamberNum, 1, 64);

        // Chambers is a TArray of per-chamber bytes (1 = loaded round).
        {
            FieldInfo ch;
            if (find_property_locked(scls, "Chambers", ch) && ch.className == "ArrayProperty" &&
                ch.offset >= 0) {
                const uintptr_t a = st + size_t(ch.offset);
                u64 data = 0;
                i32 num = 0, max = 0;
                if (read_u64(a, data) && read_i32(a + 8, num) && read_i32(a + 12, max) && data &&
                    num >= 0 && num <= 4096 && max >= 0 && max <= 4096) {
                    const uintptr_t p = uintptr_t(data);
                    if (num == 0 && max >= 1 && range_contains(g_maps.writable, p, 1)) {
                        if (write_u8(p, 1)) write_i32(a + 8, 1);
                        num = 1;
                    }
                    const i32 lim = std::min<i32>(std::min<i32>(num, max), 64);
                    if (lim > 0 && range_contains(g_maps.writable, p, size_t(lim))) {
                        for (i32 i = 0; i < lim; ++i) {
                            u8 cur = 0;
                            if (!read_val<u8>(p + size_t(i), cur, false)) break;
                            if (cur != 1) write_u8(p + size_t(i), 1);
                        }
                    }
                    // Keep ChamberNum inside the allocated array.
                    if (haveChamberNum && num >= 1 && chamberNum > num) {
                        chamberNum = std::min<i32>(num, std::max<i32>(chamberNum, 1));
                    }
                }
            }
        }

        // Bullets is the total loaded round count on this build (UInt16),
        // NOT a per-chamber bitmask. Top it up to at least the magazine
        // capacity while preserving larger values.
        if (haveBullets) {
            if (bi.className == "UInt16Property") {
                u16 cur = 0;
                if (read_u16(st + size_t(bi.offset), cur)) {
                    i32 want = std::max<i32>(i32(cur), capacity);
                    want = std::min<i32>(want, 65535);
                    if (want > i32(cur)) write_u16(st + size_t(bi.offset), u16(want));
                } else {
                    write_u16(st + size_t(bi.offset), u16(std::min<i32>(capacity, 65535)));
                }
            } else {
                i32 cur = 0;
                if (read_i32(st + size_t(bi.offset), cur)) {
                    const i32 want = std::max<i32>(cur, capacity);
                    if (want > cur) write_i32(st + size_t(bi.offset), want);
                }
            }
        }

        if (haveActive) {
            u8 active = 0;
            if (read_val<u8>(st + size_t(ai.offset), active, false) && active >= u8(chamberNum))
                write_u8(st + size_t(ai.offset), 0);
        }
        // Mark the gun state dirty only when it is not already flagged so the
        // owning client's next state push carries the refilled values.
        FieldInfo di;
        if (find_property_locked(scls, "bDirty", di) && di.className == "ByteProperty") {
            u8 dirty = 0;
            if (read_val<u8>(st + size_t(di.offset), dirty, false) && !dirty)
                write_u8(st + size_t(di.offset), 1);
        }
    }
    FieldInfo f;
    auto forceBool = [&](const char* name, u8 want) {
        if (!find_property_locked(gcls, name, f) || f.className != "BoolProperty") return;
        u8 cur = 0;
        if (read_val<u8>(gun + size_t(f.offset), cur, false) && ((cur != 0) != (want != 0)))
            write_u8(gun + size_t(f.offset), want);
    };
    forceBool("bBulletInChamber", 1);
    forceBool("bHammerReady", 1);
    forceBool("bBoltLocked", 0);
    forceBool("bChargingLocked", 0);
    // Clear transient action timers that can otherwise hold a gun between
    // rounds if the magazine/state was refilled mid-cycle.
    for (const char* name : {"BurstDelayTimer", "SlideTimer", "BoltReleaseTimer"}) {
        if (find_property_locked(gcls, name, f) && f.className == "FloatProperty") {
            float cur = 0.f;
            if (read_val(gun + size_t(f.offset), cur, false) && std::isfinite(cur) && cur > 0.f)
                write_f32(gun + size_t(f.offset), 0.f);
        }
    }
}

bool gun_mods_active_locked() {
    if (ammo_refill_active_locked()) return true;
    if (toggle_locked("weapons_hairtrigger") || toggle_locked("weapons_fastbolt") ||
        toggle_locked("interaction_easymag") || toggle_locked("weapons_evenspread") ||
        toggle_locked("weapons_invertroll") || toggle_locked("weapons_quickreload") ||
        toggle_locked("interaction_magslap") || toggle_locked("weapons_magchamber") ||
        toggle_locked("interaction_fullmerge") || toggle_locked("interaction_pocket") ||
        toggle_locked("interaction_pocketmags"))
        return true;
    if (std::fabs(slider_value_locked("weapons_recoilangle", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_recoillateral", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_recoiltrans", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_pivotpitch", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_pivotyaw", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_recoilcurve", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_burstspacing", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_recoilscale", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_spreadscale", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_recoilkick", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_reloadspeed", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_muzzleflash", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_mageject", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_recoilrecovery", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_muzzleflashdur", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_recoilperbullet", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_recoilnorm", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_pivotrecovery", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_recoilpullback", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_limitedspread", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("weapons_maggrab", 1.f) - 1.f) > 0.001f) return true;
    if (std::fabs(slider_value_locked("interaction_magslapsens", 1.f) - 1.f) > 0.001f) return true;
    const ModState* fr = state_locked("weapons_firerate");
    if (fr && fr->defInit && fr->cycle != fr->defCycle) return true;
    const ModState* mc = state_locked("weapons_magcap");
    if (mc && mc->defInit && mc->cycle != mc->defCycle) return true;
    const ModState* bc = state_locked("weapons_burstcount");
    if (bc && bc->defInit && bc->cycle != bc->defCycle) return true;
    const ModState* ck = state_locked("weapons_cocking");
    if (ck && ck->cycle != 0) return true;
    return false;
}

void apply_gun_mods_locked(uintptr_t gun) {
    if (!gun || !obj_valid_locked(gun)) {
        if (g_gunBase.valid) restore_gun_baseline_locked();
        return;
    }
    const uintptr_t gunCls = obj_class_locked(gun);
    if (!g_gunBase.valid || g_gunBase.gun != gun || g_gunBase.gunCls != gunCls) {
        if (g_gunBase.valid) restore_gun_baseline_locked();
        capture_gun_baseline_locked(gun);
    }
    // Keep the magazine baseline bound to the magazine currently referenced by
    // the held gun so mag edits follow reloads and never write a stale object.
    {
        uintptr_t curMag = 0;
        if (read_object_property_locked(gun, "Magazine", curMag) && obj_valid_locked(curMag)) {
            const uintptr_t curMagCls = obj_class_locked(curMag);
            if (curMag != g_gunBase.mag || curMagCls != g_gunBase.magCls) {
                restore_mag_baseline_locked();
                capture_mag_baseline_locked(curMag);
            }
        } else if (g_gunBase.mag) {
            restore_mag_baseline_locked();
        }
    }
    const uintptr_t cls = gunCls;
    FieldInfo fi;

    const bool rage = toggle_locked("op_rage");
    const float recoilScale = std::clamp(slider_value_locked("weapons_recoilscale", 1.f), 0.f, 5.f);
    const bool noRecoil = rage || recoilScale <= 0.0005f;
    const float spreadScale = std::clamp(slider_value_locked("weapons_spreadscale", 1.f), 0.f, 5.f);
    const bool noSpread = rage;
    const bool hairTrigger = toggle_locked("weapons_hairtrigger");
    const bool fastBolt = toggle_locked("weapons_fastbolt");
    const bool easyMag = toggle_locked("interaction_easymag");
    const bool magSlap = toggle_locked("interaction_magslap");
    const float reloadSpeed = std::clamp(slider_value_locked("weapons_reloadspeed", 1.f), 0.25f, 10.0f);
    const float kickScale = std::clamp(slider_value_locked("weapons_recoilkick", 1.f), 0.0f, 3.0f);
    const float muzzleScale = std::clamp(slider_value_locked("weapons_muzzleflash", 1.f), 0.25f, 5.0f);
    const float magEjectScale = std::clamp(slider_value_locked("weapons_mageject", 1.f), 0.0f, 5.0f);
    const bool evenSpread = toggle_locked("weapons_evenspread");
    const float recoilRecovery = std::clamp(slider_value_locked("weapons_recoilrecovery", 1.f), 0.25f, 4.0f);
    const bool invertRoll = toggle_locked("weapons_invertroll");
    const bool quickReload = toggle_locked("weapons_quickreload");
    const float muzzleDurScale = std::clamp(slider_value_locked("weapons_muzzleflashdur", 1.f), 0.25f, 5.0f);
    const float recoilPerBullet = std::clamp(slider_value_locked("weapons_recoilperbullet", 1.f), 0.0f, 5.0f);
    const float recoilNormScale = std::clamp(slider_value_locked("weapons_recoilnorm", 1.f), 0.25f, 5.0f);
    const float pivotRecovery = std::clamp(slider_value_locked("weapons_pivotrecovery", 1.f), 0.25f, 4.0f);
    const float recoilPullback = std::clamp(slider_value_locked("weapons_recoilpullback", 1.f), 0.0f, 1.0f);
    const float limitedSpread = std::clamp(slider_value_locked("weapons_limitedspread", 1.f), 0.0f, 5.0f);
    const float magGrabRate = std::clamp(slider_value_locked("weapons_maggrab", 1.f), 0.25f, 5.0f);
    const float magSlapSens = std::clamp(slider_value_locked("interaction_magslapsens", 1.f), 1.0f, 10.0f);
    const bool magChamber = toggle_locked("weapons_magchamber");
    const bool fullMerge = toggle_locked("interaction_fullmerge");
    const bool pocket = toggle_locked("interaction_pocket");
    const bool pocketMags = toggle_locked("interaction_pocketmags") || pocket;
    const float recoilAngle = std::clamp(slider_value_locked("weapons_recoilangle", 1.f), 0.f, 2.f);
    const float recoilLateral = std::clamp(slider_value_locked("weapons_recoillateral", 1.f), 0.f, 2.f);
    const float recoilTrans = std::clamp(slider_value_locked("weapons_recoiltrans", 1.f), 0.f, 2.f);
    const float pivotPitch = std::clamp(slider_value_locked("weapons_pivotpitch", 1.f), 0.f, 2.f);
    const float pivotYaw = std::clamp(slider_value_locked("weapons_pivotyaw", 1.f), 0.f, 2.f);
    const float recoilCurve = std::clamp(slider_value_locked("weapons_recoilcurve", 1.f), 0.f, 2.f);
    const float burstSpacing = std::clamp(slider_value_locked("weapons_burstspacing", 1.f), 0.25f, 4.f);
    int rateIdx = 0, magIdx = 0, burstIdx = 0, cockingIdx = 0;
    if (const ModState* s = state_locked("weapons_firerate")) rateIdx = std::clamp(s->cycle, 0, 5);
    if (const ModState* s = state_locked("weapons_magcap")) magIdx = std::clamp(s->cycle, 0, 4);
    if (const ModState* s = state_locked("weapons_burstcount")) burstIdx = std::clamp(s->cycle, 0, 5);
    if (const ModState* s = state_locked("weapons_cocking")) cockingIdx = std::clamp(s->cycle, 0, 2);
    const bool rapidFire = rage || rateIdx >= 5;

    // Recoil Multiplier: 0 (or Rage) zeroes the transient accumulators and
    // RecoilMul, 0.10 matches the old Low Recoil preset.
    if (noRecoil) {
        bool drove = false;
        if (find_property_locked(cls, "Recoil", fi) && fi.className == "FloatProperty") {
            write_f32(gun + fi.offset, 0.f);
            drove = true;
        }
        if (find_property_locked(cls, "DynamicPivotRecoil", fi) && fi.className == "FloatProperty") {
            write_f32(gun + fi.offset, 0.f);
            drove = true;
        }
        if (drove) g_gunBase.recoilTransientDriven = true;
    } else if (g_gunBase.recoilTransientDriven) {
        if (find_property_locked(cls, "Recoil", fi) && fi.className == "FloatProperty")
            write_f32(gun + fi.offset, g_gunBase.recoil);
        if (find_property_locked(cls, "DynamicPivotRecoil", fi) && fi.className == "FloatProperty")
            write_f32(gun + fi.offset, g_gunBase.pivotRecoil);
        g_gunBase.recoilTransientDriven = false;
    }
    if (find_property_locked(cls, "RecoilMul", fi) && fi.className == "FloatProperty") {
        const float factor = noRecoil ? 0.f : recoilScale;
        const float want = g_gunBase.recoilMul * factor;
        const bool drive = std::fabs(want - g_gunBase.recoilMul) > 0.0005f;
        if (drive) {
            write_f32(gun + fi.offset, want);
            g_gunBase.recoilMulDriven = true;
        } else if (g_gunBase.recoilMulDriven) {
            write_f32(gun + fi.offset, g_gunBase.recoilMul);
            g_gunBase.recoilMulDriven = false;
        }
    }

    // Spread: scale or zero BulletSpraySpread and EvenSpread.
    {
        FieldInfo fs{}, fe{};
        const bool haveSpread = find_property_locked(cls, "BulletSpraySpread", fs) && fs.className == "FloatProperty";
        const bool haveEven = find_property_locked(cls, "EvenSpread", fe) && fe.className == "FloatProperty";
        const float factor = noSpread ? 0.f : spreadScale;
        const bool drive = std::fabs(factor - 1.f) > 0.0005f;
        if (drive) {
            if (haveSpread) write_f32(gun + fs.offset, g_gunBase.spread * factor);
            if (haveEven) write_f32(gun + fe.offset, g_gunBase.evenSpread * factor);
            if (haveSpread || haveEven) g_gunBase.spreadDriven = true;
        } else if (g_gunBase.spreadDriven) {
            if (haveSpread) write_f32(gun + fs.offset, g_gunBase.spread);
            if (haveEven) write_f32(gun + fe.offset, g_gunBase.evenSpread);
            g_gunBase.spreadDriven = false;
        }
    }

    // Visual gun kick multipliers: scale the camera/weapon recoil kick fields
    // independently of the projectile's RecoilMul. 0 removes visual kick. Each
    // axis slider composes with the master kick scale.
    {
        const bool axisDrive = std::fabs(recoilAngle - 1.f) > 0.0005f ||
                               std::fabs(recoilLateral - 1.f) > 0.0005f ||
                               std::fabs(recoilTrans - 1.f) > 0.0005f ||
                               std::fabs(pivotPitch - 1.f) > 0.0005f ||
                               std::fabs(pivotYaw - 1.f) > 0.0005f ||
                               std::fabs(recoilCurve - 1.f) > 0.0005f;
        const bool drive = std::fabs(kickScale - 1.f) > 0.0005f || axisDrive;
        if (drive || g_gunBase.kickDriven) {
            auto setScaled = [&](const char* prop, float base, float axis) {
                FieldInfo f;
                if (find_property_locked(cls, prop, f) && f.className == "FloatProperty")
                    write_f32(gun + f.offset, base * kickScale * axis);
            };
            setScaled("RecoilAngleMul", g_gunBase.recoilAngleMul, recoilAngle);
            setScaled("RecoilAngleLateralMul", g_gunBase.recoilAngleLateralMul, recoilLateral);
            setScaled("RecoilTraslationMul", g_gunBase.recoilTranslatMul, recoilTrans);
            setScaled("PivotRecoilMul", g_gunBase.pivotRecoilMul, pivotPitch);
            setScaled("PivotRecoilLateralMul", g_gunBase.pivotRecoilLateralMul, pivotYaw);
            setScaled("RecoilCurveScale", g_gunBase.recoilCurveScale, recoilCurve);
            g_gunBase.kickDriven = drive;
        }
    }

    // Muzzle flash size is a purely cosmetic per-gun scale.
    if (std::fabs(muzzleScale - 1.f) > 0.0005f || g_gunBase.muzzleDriven) {
        if (find_property_locked(cls, "MuzzleFlashScale", fi) && fi.className == "FloatProperty") {
            const float want = g_gunBase.muzzleFlashScale * muzzleScale;
            if (std::fabs(want - g_gunBase.muzzleFlashScale) > 0.0005f) {
                write_f32(gun + fi.offset, want);
                g_gunBase.muzzleDriven = true;
            } else if (g_gunBase.muzzleDriven) {
                write_f32(gun + fi.offset, g_gunBase.muzzleFlashScale);
                g_gunBase.muzzleDriven = false;
            }
        }
    }

    // Fast Bolt shortens bolt/slide release durations and clears their timers.
    {
        if (fastBolt) {
            FieldInfo f;
            if (find_property_locked(cls, "BoltReleaseCooldown", f) && f.className == "FloatProperty") {
                write_f32(gun + f.offset, 0.f);
                g_gunBase.boltDriven = true;
            }
            if (find_property_locked(cls, "SlideReleaseTime", f) && f.className == "FloatProperty") {
                write_f32(gun + f.offset, 0.f);
                g_gunBase.boltDriven = true;
            }
            // BoltReleaseTimer/SlideTimer are live countdown values, not config:
            // zeroing them on disable would freeze a running timer, so only the
            // captured config durations are restored.
            if (find_property_locked(cls, "BoltReleaseTimer", f) && f.className == "FloatProperty")
                write_f32(gun + f.offset, 0.f);
            if (find_property_locked(cls, "SlideTimer", f) && f.className == "FloatProperty")
                write_f32(gun + f.offset, 0.f);
        } else if (g_gunBase.boltDriven) {
            FieldInfo f;
            if (find_property_locked(cls, "BoltReleaseCooldown", f) && f.className == "FloatProperty")
                write_f32(gun + f.offset, g_gunBase.boltReleaseCooldown);
            if (find_property_locked(cls, "SlideReleaseTime", f) && f.className == "FloatProperty")
                write_f32(gun + f.offset, g_gunBase.slideReleaseTime);
            g_gunBase.boltDriven = false;
        }
    }

    // Fire rate: FireRate is the delay between shots in seconds (AK 0.085,
    // Uzi 0.062, ...), so boosting the rate divides the interval. Rapid Fire
    // forces an almost per-frame interval and clears FireRateTimer/FireDelay.
    {
        static const float kRateMult[6] = {1.f, 2.f, 4.f, 8.f, 16.f, 1000.f};
        const bool rateDriven = rapidFire || rateIdx > 0;
        if (g_gunBase.fireRate > 0.0001f && find_property_locked(cls, "FireRate", fi) &&
            fi.className == "FloatProperty") {
            float want = g_gunBase.fireRate / kRateMult[rateIdx];
            if (rapidFire) want = std::min(want, 0.008f);
            want = std::max(want, 0.004f);
            if (rateDriven && want < g_gunBase.fireRate - 0.0005f) {
                write_f32(gun + fi.offset, want);
                g_gunBase.fireRateDriven = true;
            } else if (g_gunBase.fireRateDriven) {
                write_f32(gun + fi.offset, g_gunBase.fireRate);
                g_gunBase.fireRateDriven = false;
            }
        }
        if (find_property_locked(cls, "FireDelay", fi) && fi.className == "FloatProperty") {
            if (rateDriven && g_gunBase.fireDelay > 0.0005f) {
                write_f32(gun + fi.offset, 0.f);
                g_gunBase.fireDelayDriven = true;
            } else if (!rateDriven && g_gunBase.fireDelayDriven) {
                write_f32(gun + fi.offset, g_gunBase.fireDelay);
                g_gunBase.fireDelayDriven = false;
            }
        }
        if (find_property_locked(cls, "FireRateTimer", fi) && fi.className == "FloatProperty") {
            if (rapidFire) {
                float cur = 0.f;
                if (read_val(gun + fi.offset, cur, false) && cur > 0.f) write_f32(gun + fi.offset, 0.f);
                g_gunBase.timerDriven = true;
            } else {
                g_gunBase.timerDriven = false;
            }
        }
    }

    // Hair trigger lowers the trigger travel needed to start firing.
    if (find_property_locked(cls, "FireThreashold", fi) && fi.className == "FloatProperty") {
        if (hairTrigger && g_gunBase.fireThreshold > 0.001f) {
            write_f32(gun + fi.offset, 0.001f);
            g_gunBase.thresholdDriven = true;
        } else if (!hairTrigger && g_gunBase.thresholdDriven) {
            write_f32(gun + fi.offset, g_gunBase.fireThreshold);
            g_gunBase.thresholdDriven = false;
        }
    }

    // Reload timing: Reload Speed scales the reload / magazine timers
    // continuously (2x halves durations, 10x is nearly instant, 0.25x is four
    // times slower) and restores the captured baselines at 1x.
    {
        const bool anyReload = std::fabs(reloadSpeed - 1.f) > 0.0005f;
        const float reloadMul = 1.f / std::max(reloadSpeed, 0.25f);
        FieldInfo f1{}, f2{};
        const bool have1 = find_property_locked(cls, "ReloadCooldown", f1) && f1.className == "FloatProperty";
        const bool have2 = find_property_locked(cls, "ManualReloadCooldown", f2) && f2.className == "FloatProperty";
        if (anyReload) {
            bool drove = false;
            auto driveGun = [&](bool have, const FieldInfo& f, float base) {
                if (!have || base <= 0.01f) return;
                const float want = base * reloadMul;
                if (std::fabs(want - base) > 0.0005f) {
                    write_f32(gun + f.offset, want);
                    drove = true;
                } else if (g_gunBase.reloadDriven) {
                    write_f32(gun + f.offset, base);
                }
            };
            driveGun(have1, f1, g_gunBase.reloadCooldown);
            driveGun(have2, f2, g_gunBase.manualReloadCooldown);
            g_gunBase.reloadDriven = drove;
        } else if (g_gunBase.reloadDriven) {
            if (have1) write_f32(gun + f1.offset, g_gunBase.reloadCooldown);
            if (have2) write_f32(gun + f2.offset, g_gunBase.manualReloadCooldown);
            g_gunBase.reloadDriven = false;
        }
        if (mag_baseline_valid_locked()) {
            const uintptr_t mag = g_gunBase.mag;
            const uintptr_t mcls = obj_class_locked(mag);
            FieldInfo mf;
            bool droveMag = false;
            auto driveMag = [&](const char* prop, float base) {
                if (!find_property_locked(mcls, prop, mf) || mf.className != "FloatProperty") return;
                if (base <= 0.001f) return;
                const float want = base * reloadMul;
                if (std::fabs(want - base) > 0.0005f) {
                    write_f32(mag + mf.offset, want);
                    droveMag = true;
                } else if (g_gunBase.magReloadDriven) {
                    write_f32(mag + mf.offset, base);
                }
            };
            if (anyReload) {
                driveMag("InsertTime", g_gunBase.insertTime);
                driveMag("MagSlideTime", g_gunBase.magSlideTime);
                driveMag("NoInsertDelay", g_gunBase.noInsertDelay);
                g_gunBase.magReloadDriven = droveMag;
            } else if (g_gunBase.magReloadDriven) {
                if (find_property_locked(mcls, "InsertTime", mf) && mf.className == "FloatProperty")
                    write_f32(mag + mf.offset, g_gunBase.insertTime);
                if (find_property_locked(mcls, "MagSlideTime", mf) && mf.className == "FloatProperty")
                    write_f32(mag + mf.offset, g_gunBase.magSlideTime);
                if (find_property_locked(mcls, "NoInsertDelay", mf) && mf.className == "FloatProperty")
                    write_f32(mag + mf.offset, g_gunBase.noInsertDelay);
                g_gunBase.magReloadDriven = false;
            }
        }
    }

    // Magazine handling: Easy Mag Slide and Magazine Eject Force.
    if (mag_baseline_valid_locked()) {
        const uintptr_t mag = g_gunBase.mag;
        const uintptr_t mcls = obj_class_locked(mag);
        FieldInfo mf;
        if (find_property_locked(mcls, "bEasyMagSlide", mf) && mf.className == "BoolProperty") {
            if (easyMag) {
                write_u8(mag + mf.offset, 1);
                g_gunBase.easyMagDriven = true;
            } else if (g_gunBase.easyMagDriven) {
                write_u8(mag + mf.offset, g_gunBase.easyMagSlide);
                g_gunBase.easyMagDriven = false;
            }
        }
        if (find_property_locked(mcls, "bAllowMagSlap", mf) && mf.className == "BoolProperty") {
            const i32 slapOff = mf.offset;
            i32 slapTimeOff = -1;
            FieldInfo mt;
            if (find_property_locked(mcls, "SlapReinsertTime", mt) && mt.className == "FloatProperty")
                slapTimeOff = mt.offset;
            if (magSlap) {
                write_u8(mag + size_t(slapOff), 1);
                if (slapTimeOff >= 0) {
                    const float base = g_gunBase.slapReinsertTime;
                    write_f32(mag + size_t(slapTimeOff), base > 0.03f ? 0.03f : base);
                }
                g_gunBase.magSlapDriven = true;
            } else if (g_gunBase.magSlapDriven) {
                write_u8(mag + size_t(slapOff), g_gunBase.allowMagSlap);
                if (slapTimeOff >= 0) write_f32(mag + size_t(slapTimeOff), g_gunBase.slapReinsertTime);
                g_gunBase.magSlapDriven = false;
            }
        } else if (magSlap) {
            FieldInfo mt;
            if (find_property_locked(mcls, "SlapReinsertTime", mt) && mt.className == "FloatProperty") {
                const float base = g_gunBase.slapReinsertTime;
                write_f32(mag + size_t(mt.offset), base > 0.03f ? 0.03f : base);
                g_gunBase.magSlapDriven = true;
            }
        } else if (g_gunBase.magSlapDriven) {
            FieldInfo mt;
            if (find_property_locked(mcls, "SlapReinsertTime", mt) && mt.className == "FloatProperty")
                write_f32(mag + size_t(mt.offset), g_gunBase.slapReinsertTime);
            g_gunBase.magSlapDriven = false;
        }
        if (std::fabs(magEjectScale - 1.f) > 0.0005f || g_gunBase.magEjectDriven) {
            if (find_property_locked(mcls, "MagEjectMultiplier", mf) && mf.className == "FloatProperty") {
                const float want = g_gunBase.magEjectMultiplier * magEjectScale;
                if (std::fabs(want - g_gunBase.magEjectMultiplier) > 0.0005f) {
                    write_f32(mag + mf.offset, want);
                    g_gunBase.magEjectDriven = true;
                } else if (g_gunBase.magEjectDriven) {
                    write_f32(mag + mf.offset, g_gunBase.magEjectMultiplier);
                    g_gunBase.magEjectDriven = false;
                }
            }
        }
    }

    // Magazine capacity multiplier (8x corresponds to the removed Oversized
    // Magazines / Infinite Mag toggles).
    if (mag_baseline_valid_locked() && g_gunBase.maxBullets > 0) {
        static const i32 kMagMult[5] = {1, 2, 4, 8, 16};
        FieldInfo mi;
        if (find_property_locked(obj_class_locked(g_gunBase.mag), "MaxBullets", mi) &&
            mi.className == "IntProperty") {
            const i32 mult = kMagMult[magIdx];
            if (mult > 1) {
                write_i32(g_gunBase.mag + mi.offset, g_gunBase.maxBullets * mult);
                g_gunBase.magDriven = true;
            } else if (g_gunBase.magDriven) {
                write_i32(g_gunBase.mag + mi.offset, g_gunBase.maxBullets);
                g_gunBase.magDriven = false;
            }
        }
    }

    // Burst Count: override VRGun BurstCount and cap BurstDelay so burst-fire
    // modes fire the requested rounds quickly. Default restores both baselines.
    {
        static const i32 kBurst[6] = {0, 3, 5, 8, 12, 20};
        FieldInfo bc{}, bd{};
        const bool haveBc = find_property_locked(cls, "BurstCount", bc) && bc.className == "IntProperty";
        const bool haveBd = find_property_locked(cls, "BurstDelay", bd) && bd.className == "FloatProperty";
        const bool spacingActive = std::fabs(burstSpacing - 1.f) > 0.001f;
        if (burstIdx > 0) {
            if (haveBc) {
                write_i32(gun + size_t(bc.offset), kBurst[std::clamp(burstIdx, 0, 5)]);
                g_gunBase.burstCountDriven = true;
            }
            if (haveBd) {
                const float base = g_gunBase.burstDelay;
                const float want = (base > 0.04f ? 0.04f : base) * burstSpacing;
                if (std::fabs(want - base) > 0.0005f || base == 0.f) write_f32(gun + size_t(bd.offset), want);
                g_gunBase.burstDelayDriven = true;
            }
        } else {
            // Default must restore BurstCount even while Burst Spacing stays
            // active; the two overrides are tracked separately.
            if (haveBc && g_gunBase.burstCountDriven) {
                write_i32(gun + size_t(bc.offset), g_gunBase.burstCount);
                g_gunBase.burstCountDriven = false;
            }
            if (spacingActive && haveBd && g_gunBase.burstDelay > 0.0001f) {
                write_f32(gun + size_t(bd.offset), g_gunBase.burstDelay * burstSpacing);
                g_gunBase.burstDelayDriven = true;
            } else if (haveBd && g_gunBase.burstDelayDriven) {
                write_f32(gun + size_t(bd.offset), g_gunBase.burstDelay);
                g_gunBase.burstDelayDriven = false;
            }
        }
    }

    // Even Spread: force VRGun bUseEvenSpread=true.
    if (find_property_locked(cls, "bUseEvenSpread", fi) && fi.className == "BoolProperty") {
        if (evenSpread) {
            write_u8(gun + size_t(fi.offset), 1);
            g_gunBase.evenSpreadDriven = true;
        } else if (g_gunBase.evenSpreadDriven) {
            write_u8(gun + size_t(fi.offset), g_gunBase.useEvenSpread);
            g_gunBase.evenSpreadDriven = false;
        }
    }

    // Recoil Recovery: divide CounterRecoilDuration by the slider factor.
    if (find_property_locked(cls, "CounterRecoilDuration", fi) && fi.className == "FloatProperty") {
        const float base = g_gunBase.counterRecoilDuration;
        const bool rrActive = std::fabs(recoilRecovery - 1.f) > 0.001f;
        if (rrActive && base > 0.0001f) {
            const float want = std::max(base / recoilRecovery, 0.001f);
            if (std::fabs(want - base) > 0.0005f) {
                write_f32(gun + size_t(fi.offset), want);
                g_gunBase.recoilRecoveryDriven = true;
            } else if (g_gunBase.recoilRecoveryDriven) {
                write_f32(gun + size_t(fi.offset), base);
                g_gunBase.recoilRecoveryDriven = false;
            }
        } else if (g_gunBase.recoilRecoveryDriven) {
            write_f32(gun + size_t(fi.offset), base);
            g_gunBase.recoilRecoveryDriven = false;
        }
    }

    // Invert Roll Recoil: flip the captured boolean baseline while active.
    if (find_property_locked(cls, "bInvertRollRecoil", fi) && fi.className == "BoolProperty") {
        if (invertRoll) {
            write_u8(gun + size_t(fi.offset), g_gunBase.invertRollRecoil ? 0 : 1);
            g_gunBase.invertRollDriven = true;
        } else if (g_gunBase.invertRollDriven) {
            write_u8(gun + size_t(fi.offset), g_gunBase.invertRollRecoil);
            g_gunBase.invertRollDriven = false;
        }
    }

    // Quick Reload Chamber: enable VRGun bTakeBulletOnQuickReload.
    if (find_property_locked(cls, "bTakeBulletOnQuickReload", fi) && fi.className == "BoolProperty") {
        if (quickReload) {
            write_u8(gun + size_t(fi.offset), 1);
            g_gunBase.quickReloadDriven = true;
        } else if (g_gunBase.quickReloadDriven) {
            write_u8(gun + size_t(fi.offset), g_gunBase.takeBulletOnQuickReload);
            g_gunBase.quickReloadDriven = false;
        }
    }

    // Muzzle Flash Duration: scale the held gun's flash lifetime.
    if (find_property_locked(cls, "MuzzleFlashDuration", fi) && fi.className == "FloatProperty") {
        const bool durActive = std::fabs(muzzleDurScale - 1.f) > 0.001f;
        const float base = g_gunBase.muzzleFlashDuration;
        if (durActive) {
            write_f32(gun + size_t(fi.offset), base * muzzleDurScale);
            g_gunBase.muzzleDurDriven = true;
        } else if (g_gunBase.muzzleDurDriven) {
            write_f32(gun + size_t(fi.offset), base);
            g_gunBase.muzzleDurDriven = false;
        }
    }

    // v0.2.6 weapon tuning: scale or divide reflected VRGun floats and restore
    // each captured baseline when its control returns to the default value.
    {
        auto driveScaledFloat = [&](const char* prop, float base, float factor, bool divide, bool& flag) {
            FieldInfo f;
            if (!find_property_locked(cls, prop, f) || f.className != "FloatProperty") return;
            const bool active = std::fabs(factor - 1.f) > 0.001f;
            if (active && base > 0.0001f) {
                const float want = divide ? std::max(base / factor, 0.001f) : base * factor;
                if (std::fabs(want - base) > 0.0005f) {
                    write_f32(gun + f.offset, want);
                    flag = true;
                } else if (flag) {
                    write_f32(gun + f.offset, base);
                    flag = false;
                }
            } else if (flag) {
                write_f32(gun + f.offset, base);
                flag = false;
            }
        };
        driveScaledFloat("RecoilPerBullet", g_gunBase.recoilPerBullet, recoilPerBullet, false,
                         g_gunBase.recoilPerBulletDriven);
        driveScaledFloat("RecoilNormalizationRate", g_gunBase.recoilNormalizationRate, recoilNormScale, false,
                         g_gunBase.recoilNormDriven);
        driveScaledFloat("CounterPivotRecoilDuration", g_gunBase.counterPivotRecoilDuration, pivotRecovery, true,
                         g_gunBase.pivotRecoveryDriven);
        driveScaledFloat("CounterRecoilPullback", g_gunBase.counterRecoilPullback, recoilPullback, false,
                         g_gunBase.recoilPullbackDriven);
        driveScaledFloat("LimitedBulletSpraySpreadMul", g_gunBase.limitedBulletSpraySpreadMul, limitedSpread,
                         false, g_gunBase.limitedSpreadDriven);
        driveScaledFloat("MagGrabRateMax", g_gunBase.magGrabRateMax, magGrabRate, false,
                         g_gunBase.magGrabDriven);
    }

    // Cocking Bypass: Skip First enables bSkipFirstCock; No Cocking enables
    // bDisableCocking. Both captured baselines are restored on Default.
    {
        FieldInfo fs{}, fd{};
        const bool haveSkip = find_property_locked(cls, "bSkipFirstCock", fs) && fs.className == "BoolProperty";
        const bool haveDisable =
                find_property_locked(cls, "bDisableCocking", fd) && fd.className == "BoolProperty";
        if (cockingIdx != 0) {
            if (haveSkip) write_u8(gun + fs.offset, cockingIdx == 1 ? 1 : g_gunBase.skipFirstCock);
            if (haveDisable) write_u8(gun + fd.offset, cockingIdx == 2 ? 1 : g_gunBase.disableCocking);
            if (haveSkip || haveDisable) g_gunBase.cockingDriven = true;
        } else if (g_gunBase.cockingDriven) {
            if (haveSkip) write_u8(gun + fs.offset, g_gunBase.skipFirstCock);
            if (haveDisable) write_u8(gun + fd.offset, g_gunBase.disableCocking);
            g_gunBase.cockingDriven = false;
        }
    }

    // Magazine Chambers Round: enable bReloadChamberByMagazine and bChamberOnMagazine.
    {
        FieldInfo f1{}, f2{};
        const bool h1 = find_property_locked(cls, "bReloadChamberByMagazine", f1) &&
                        f1.className == "BoolProperty";
        const bool h2 = find_property_locked(cls, "bChamberOnMagazine", f2) && f2.className == "BoolProperty";
        if (magChamber) {
            if (h1) write_u8(gun + f1.offset, 1);
            if (h2) write_u8(gun + f2.offset, 1);
            if (h1 || h2) g_gunBase.magChamberDriven = true;
        } else if (g_gunBase.magChamberDriven) {
            if (h1) write_u8(gun + f1.offset, g_gunBase.reloadChamberByMagazine);
            if (h2) write_u8(gun + f2.offset, g_gunBase.chamberOnMagazine);
            g_gunBase.magChamberDriven = false;
        }
    }

    // Pocket Heavy Weapons (gun side): force VRItem bCanBePocketed true.
    if (find_property_locked(cls, "bCanBePocketed", fi) && fi.className == "BoolProperty") {
        if (pocket) {
            write_u8(gun + fi.offset, 1);
            g_gunBase.pocketGunDriven = true;
        } else if (g_gunBase.pocketGunDriven) {
            write_u8(gun + fi.offset, g_gunBase.gunCanBePocketed);
            g_gunBase.pocketGunDriven = false;
        }
    }

    // v0.2.6 magazine tuning on the currently referenced magazine.
    if (mag_baseline_valid_locked()) {
        const uintptr_t mag = g_gunBase.mag;
        const uintptr_t mcls = obj_class_locked(mag);
        // Mag Slap Sensitivity: divide both slap thresholds by the slider factor.
        {
            FieldInfo fv{}, ff{};
            const bool hv = find_property_locked(mcls, "SlapVelocityThreshold", fv) &&
                            fv.className == "FloatProperty";
            const bool hf = find_property_locked(mcls, "SlapForwardThreshold", ff) &&
                            ff.className == "FloatProperty";
            const bool active = std::fabs(magSlapSens - 1.f) > 0.001f;
            if (active) {
                if (hv && g_gunBase.slapVelocityThreshold > 0.0001f)
                    write_f32(mag + fv.offset, g_gunBase.slapVelocityThreshold / magSlapSens);
                if (hf && g_gunBase.slapForwardThreshold > 0.0001f)
                    write_f32(mag + ff.offset, g_gunBase.slapForwardThreshold / magSlapSens);
                if (hv || hf) g_gunBase.magSlapSensDriven = true;
            } else if (g_gunBase.magSlapSensDriven) {
                if (hv) write_f32(mag + fv.offset, g_gunBase.slapVelocityThreshold);
                if (hf) write_f32(mag + ff.offset, g_gunBase.slapForwardThreshold);
                g_gunBase.magSlapSensDriven = false;
            }
        }
        // Full Mag Merge: enable bForceFullMerge and bMergeAmmoCount.
        {
            FieldInfo f1{}, f2{};
            const bool h1 = find_property_locked(mcls, "bForceFullMerge", f1) && f1.className == "BoolProperty";
            const bool h2 = find_property_locked(mcls, "bMergeAmmoCount", f2) && f2.className == "BoolProperty";
            if (fullMerge) {
                if (h1) write_u8(mag + f1.offset, 1);
                if (h2) write_u8(mag + f2.offset, 1);
                if (h1 || h2) g_gunBase.fullMergeDriven = true;
            } else if (g_gunBase.fullMergeDriven) {
                if (h1) write_u8(mag + f1.offset, g_gunBase.forceFullMerge);
                if (h2) write_u8(mag + f2.offset, g_gunBase.mergeAmmoCount);
                g_gunBase.fullMergeDriven = false;
            }
        }
        // Pocket Heavy Weapons (magazine side). Pocket Magazines forces only
        // the magazine flag; the gun-side toggle drives the gun flag.
        FieldInfo mp;
        if (find_property_locked(mcls, "bCanBePocketed", mp) && mp.className == "BoolProperty") {
            if (pocketMags) {
                write_u8(mag + mp.offset, 1);
                g_gunBase.pocketMagDriven = true;
            } else if (g_gunBase.pocketMagDriven) {
                write_u8(mag + mp.offset, g_gunBase.magCanBePocketed);
                g_gunBase.pocketMagDriven = false;
            }
        }
    }
}

// ---------------------------------------------------------------------------
// Avatar / reference skeleton sampling for world-space ESP markers
// ---------------------------------------------------------------------------
// USkeletalMesh reference skeleton offsets validated on this UE 5.1 build:
//   +0x2e8 TArray<FMeshBoneInfo> (12-byte entries: FName + i32 ParentIndex)
//   +0x2f8 TArray<FTransform>    (0x60-byte FTransform stride)
constexpr size_t kSkmRefInfoOff = 0x2e8;
constexpr size_t kSkmRefPoseOff = 0x2f8;
constexpr size_t kRefInfoStride = 12;
constexpr size_t kRefPoseStride = 0x60;

struct KeyBoneSpec {
    const char* primary;
    const char* alt;
};
const KeyBoneSpec kKeyBoneSpecs[kEspMaxBones] = {
        {"root", nullptr},              // 0
        {"pelvis", "hips"},             // 1
        {"spine_01", "spine1"},         // 2
        {"spine_02", "spine2"},         // 3
        {"spine_03", "chest"},          // 4
        {"clavicle_l", "clavicle_left"},  // 5
        {"upperarm_l", "upperarm_left"},  // 6
        {"lowerarm_l", "lowerarm_left"},  // 7
        {"hand_l", "hand_left"},          // 8
        {"clavicle_r", "clavicle_right"}, // 9
        {"upperarm_r", "upperarm_right"}, // 10
        {"lowerarm_r", "lowerarm_right"}, // 11
        {"hand_r", "hand_right"},         // 12
        {"neck_01", "neck"},              // 13
        {"head", nullptr},                // 14
        {"thigh_l", "thigh_left"},        // 15
        {"calf_l", "calf_left"},          // 16
        {"foot_l", "foot_left"},          // 17
        {"thigh_r", "thigh_right"},       // 18
        {"calf_r", "calf_right"},         // 19
        {"foot_r", "foot_right"},         // 20
        {nullptr, nullptr},               // 21 (spare)
};
constexpr int kRolePelvis = 1, kRoleChest = 4, kRoleNeck = 13, kRoleHead = 14;
constexpr int kRoleHandL = 8, kRoleHandR = 12, kRoleFootL = 17, kRoleFootR = 20;

std::string lower_ascii(std::string s) {
    for (char& c : s) c = char(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

bool read_tarray_locked(uintptr_t addr, uintptr_t& data, i32& num, i32& max) {
    u64 p = 0;
    i32 n = 0, m = 0;
    if (!read_u64(addr, p) || !read_i32(addr + 8, n) || !read_i32(addr + 12, m)) return false;
    data = uintptr_t(p);
    num = n;
    max = m;
    return true;
}

bool build_ref_skeleton_cache_locked(uintptr_t skm, RefSkeletonCache& c) {
    c = RefSkeletonCache{};
    c.skm = skm;
    if (!skm || !obj_valid_locked(skm)) return false;
    uintptr_t infoPtr = 0;
    i32 infoNum = 0, infoMax = 0;
    if (!read_tarray_locked(skm + kSkmRefInfoOff, infoPtr, infoNum, infoMax)) return false;
    if (infoNum < 4 || infoNum > 1024 || !readable_fast(infoPtr, size_t(infoNum) * kRefInfoStride)) return false;
    const int n = infoNum;
    std::vector<i32> parent(size_t(n), -1);
    std::vector<std::string> names(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i) {
        raw_fname_locked(infoPtr + size_t(i) * kRefInfoStride, names[size_t(i)]);
        names[size_t(i)] = lower_ascii(names[size_t(i)]);
        i32 p = -1;
        if (read_i32(infoPtr + size_t(i) * kRefInfoStride + 8, p) && p >= 0 && p < n) parent[size_t(i)] = p;
    }
    int foundKeys = 0;
    for (int k = 0; k < kEspMaxBones && kKeyBoneSpecs[k].primary; ++k) {
        const char* spec[2] = {kKeyBoneSpecs[k].primary, kKeyBoneSpecs[k].alt};
        int found = -1;
        for (int s = 0; s < 2 && found < 0; ++s) {
            if (!spec[s]) continue;
            for (int i = 0; i < n; ++i) {
                if (names[size_t(i)] == spec[s]) {
                    found = i;
                    break;
                }
            }
        }
        c.keyRefIdx[k] = found;
        if (found >= 0) ++foundKeys;
    }
    // Loose matching keeps skeleton ESP alive on non-standard character meshes.
    auto findLoose = [&](int k, const char* needle) {
        if (k < 0 || k >= kEspMaxBones || c.keyRefIdx[k] >= 0) return;
        for (int i = 0; i < n; ++i) {
            if (names[size_t(i)].find(needle) != std::string::npos) {
                c.keyRefIdx[k] = i;
                ++foundKeys;
                return;
            }
        }
    };
    findLoose(kRolePelvis, "pelvis");
    findLoose(kRoleChest, "spine_03");
    findLoose(kRoleNeck, "neck");
    findLoose(kRoleHead, "head");
    findLoose(kRoleHandL, "hand_l");
    findLoose(kRoleHandR, "hand_r");
    findLoose(kRoleFootL, "foot_l");
    findLoose(kRoleFootR, "foot_r");
    if (foundKeys < 4) return false;
    c.boneCount = foundKeys;
    c.refBoneCount = n;
    std::vector<i32> refToKey(size_t(n), -1);
    for (int k = 0; k < kEspMaxBones; ++k) {
        if (c.keyRefIdx[k] >= 0 && c.keyRefIdx[k] < n) refToKey[size_t(c.keyRefIdx[k])] = k;
    }
    for (int k = 0; k < kEspMaxBones; ++k) {
        c.keyParent[k] = -1;
        const int ri = c.keyRefIdx[k];
        if (ri < 0 || ri >= n) continue;
        i32 p = parent[size_t(ri)];
        for (int guard = 0; guard < 64 && p >= 0 && p < n; ++guard) {
            const int pk = refToKey[size_t(p)];
            if (pk >= 0 && pk != k) {
                c.keyParent[k] = static_cast<signed char>(pk);
                break;
            }
            p = parent[size_t(p)];
        }
    }
    c.refParent = std::move(parent);
    return true;
}

// World-space key-bone sample for one avatar. Positions are Unreal centimetres.
struct SkeletonPose {
    int boneCount = 0;
    float pos[kEspMaxBones][3] = {};
    signed char parent[kEspMaxBones];
    bool valid[kEspMaxBones] = {};
    bool hasHead = false, hasNeck = false, hasChest = false, hasPelvis = false;
    bool hasHand[2] = {false, false};
    bool hasFoot[2] = {false, false};
    double head[3] = {}, neck[3] = {}, chest[3] = {}, pelvis[3] = {};
    double hand[2][3] = {};
    double foot[2][3] = {};
    SkeletonPose() {
        for (int i = 0; i < kEspMaxBones; ++i) parent[i] = -1;
    }
};

void quat_normalize(double q[4]) {
    const double n = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
    if (n > 1e-9 && std::isfinite(n)) {
        for (int i = 0; i < 4; ++i) q[i] /= n;
    } else {
        q[0] = q[1] = q[2] = 0.0;
        q[3] = 1.0;
    }
}

void quat_mul(const double a[4], const double b[4], double out[4]) {
    const double ax = a[0], ay = a[1], az = a[2], aw = a[3];
    const double bx = b[0], by = b[1], bz = b[2], bw = b[3];
    out[0] = aw * bx + ax * bw + ay * bz - az * by;
    out[1] = aw * by - ax * bz + ay * bw + az * bx;
    out[2] = aw * bz + ax * by - ay * bx + az * bw;
    out[3] = aw * bw - ax * bx - ay * by - az * bz;
}

// Forward-kinematics cache slot for one reference-skeleton bone: transform in
// avatar/component-local space plus the generation it was solved for.
struct RefBoneWorld {
    u32 gen = 0;
    bool ok = false;
    double t[3] = {0, 0, 0};
    double q[4] = {0, 0, 0, 1};
    double s[3] = {1, 1, 1};
};

bool sample_skeleton_locked(const AimActor& a, const double compT[3], const double compQ[4],
                            const double compS[3], SkeletonPose& out) {
    out = SkeletonPose{};
    if (!a.hasSkel || a.skel.skm == 0 || !a.skel.boneCount) return false;
    uintptr_t arr = 0;
    i32 num = 0, maxN = 0;
    bool have = false;
    bool componentSpace = false;
    if (a.cachedCompOff >= 0 && a.avatarComp && obj_valid_locked(a.avatarComp) &&
        read_tarray_locked(a.avatarComp + size_t(a.cachedCompOff), arr, num, maxN) && num > 0 &&
        num <= 2048 && readable_fast(arr, size_t(num) * kRefPoseStride)) {
        have = true;
        componentSpace = true;
    }
    if (!have) {
        uintptr_t ref = 0;
        i32 rnum = 0, rmax = 0;
        if (read_tarray_locked(a.skel.skm + kSkmRefPoseOff, ref, rnum, rmax) && rnum > 0 &&
            rnum <= 2048 && readable_fast(ref, size_t(rnum) * kRefPoseStride)) {
            arr = ref;
            num = rnum;
            have = true;
        }
    }
    if (!have) return false;
    if (!componentSpace) {
        // RawRefBonePose holds each bone's local-to-parent transform, not a
        // component-space transform. Compose the parent chain so head/feet and
        // skeleton markers land at true world positions. The parent array and
        // solved chain are scratch-only; the cache is rebuilt when the mesh
        // changes, so there is nothing persistent to invalidate here.
        static thread_local std::vector<RefBoneWorld> solved;
        static thread_local u32 solvedGen = 0;
        if (++solvedGen == 0) {
            for (auto& c : solved) c.gen = 0;
            solvedGen = 1;
        }
        const size_t refLimit = std::min<size_t>(size_t(num), a.skel.refParent.size());
        if (solved.size() < refLimit) solved.resize(refLimit);
        const u32 gen = solvedGen;
        auto solve = [&](auto&& self, i32 idx, RefBoneWorld& dst) -> bool {
            if (idx < 0 || size_t(idx) >= refLimit) return false;
            RefBoneWorld& slot = solved[size_t(idx)];
            if (slot.gen == gen) {
                dst = slot;
                return slot.ok;
            }
            slot.gen = gen;
            slot.ok = false;
            const uintptr_t base = arr + size_t(idx) * kRefPoseStride;
            double lq[4] = {0, 0, 0, 1}, lt[3] = {0, 0, 0}, ls[3] = {1, 1, 1};
            if (!read_mem(base, lq, sizeof(lq)) ||
                !read_mem(base + 0x20, lt, sizeof(lt)) ||
                !read_mem(base + 0x40, ls, sizeof(ls)))
                return false;
            double qn = lq[0] * lq[0] + lq[1] * lq[1] + lq[2] * lq[2] + lq[3] * lq[3];
            if (!(qn > 0.5 && qn < 2.0)) return false;
            for (int i = 0; i < 4; ++i) {
                if (!std::isfinite(lq[i])) return false;
            }
            for (int i = 0; i < 3; ++i) {
                if (!std::isfinite(lt[i]) || std::fabs(lt[i]) > 1e5) return false;
                if (!std::isfinite(ls[i]) || std::fabs(ls[i]) > 100.0) return false;
            }
            quat_normalize(lq);
            const i32 par = a.skel.refParent[size_t(idx)];
            if (par < 0) {
                for (int i = 0; i < 3; ++i) {
                    slot.t[i] = lt[i];
                    slot.s[i] = ls[i];
                }
                for (int i = 0; i < 4; ++i) slot.q[i] = lq[i];
                slot.ok = true;
                dst = slot;
                return true;
            }
            RefBoneWorld parent;
            if (!self(self, par, parent)) return false;
            const double scaled[3] = {lt[0] * parent.s[0], lt[1] * parent.s[1], lt[2] * parent.s[2]};
            double rel[3] = {0, 0, 0};
            quat_rotate(parent.q, scaled, rel);
            for (int i = 0; i < 3; ++i) {
                const double v = parent.t[i] + rel[i];
                const double s = parent.s[i] * ls[i];
                if (!std::isfinite(v) || std::fabs(v) > 1e5 || !std::isfinite(s) ||
                    std::fabs(s) > 100.0)
                    return false;
                slot.t[i] = v;
                slot.s[i] = s;
            }
            quat_mul(parent.q, lq, slot.q);
            quat_normalize(slot.q);
            slot.ok = true;
            dst = slot;
            return true;
        };
        for (int k = 0; k < kEspMaxBones; ++k) {
            const int ri = a.skel.keyRefIdx[k];
            if (ri < 0 || ri >= num) continue;
            RefBoneWorld cs;
            if (!solve(solve, ri, cs)) continue;
            const double scaled[3] = {cs.t[0] * compS[0], cs.t[1] * compS[1], cs.t[2] * compS[2]};
            double rel[3] = {0, 0, 0};
            quat_rotate(compQ, scaled, rel);
            const double wx = compT[0] + rel[0], wy = compT[1] + rel[1], wz = compT[2] + rel[2];
            if (!std::isfinite(wx) || !std::isfinite(wy) || !std::isfinite(wz) || std::fabs(wx) > 1e8 ||
                std::fabs(wy) > 1e8 || std::fabs(wz) > 1e8)
                continue;
            out.pos[k][0] = float(wx);
            out.pos[k][1] = float(wy);
            out.pos[k][2] = float(wz);
            out.valid[k] = true;
            out.parent[k] = a.skel.keyParent[k];
            ++out.boneCount;
        }
    } else {
        for (int k = 0; k < kEspMaxBones; ++k) {
            const int ri = a.skel.keyRefIdx[k];
            if (ri < 0 || ri >= num) continue;
            const uintptr_t base = arr + size_t(ri) * kRefPoseStride;
            double lq[4] = {0, 0, 0, 1}, lt[3] = {0, 0, 0};
            if (!read_mem(base, lq, sizeof(lq)) || !read_mem(base + 0x20, lt, sizeof(lt))) continue;
            const double qn = lq[0] * lq[0] + lq[1] * lq[1] + lq[2] * lq[2] + lq[3] * lq[3];
            if (!(qn > 0.5 && qn < 2.0)) continue;
            bool ok = true;
            for (int i = 0; i < 3; ++i) {
                if (!std::isfinite(lt[i]) || std::fabs(lt[i]) > 1e5) ok = false;
            }
            if (!ok) continue;
            const double scaled[3] = {lt[0] * compS[0], lt[1] * compS[1], lt[2] * compS[2]};
            double rel[3] = {0, 0, 0};
            quat_rotate(compQ, scaled, rel);
            const double wx = compT[0] + rel[0], wy = compT[1] + rel[1], wz = compT[2] + rel[2];
            if (!std::isfinite(wx) || !std::isfinite(wy) || !std::isfinite(wz) || std::fabs(wx) > 1e8 ||
                std::fabs(wy) > 1e8 || std::fabs(wz) > 1e8)
                continue;
            out.pos[k][0] = float(wx);
            out.pos[k][1] = float(wy);
            out.pos[k][2] = float(wz);
            out.valid[k] = true;
            out.parent[k] = a.skel.keyParent[k];
            ++out.boneCount;
        }
    }
    if (out.boneCount < 4) {
        out = SkeletonPose{};
        return false;
    }
    {
        // Reject degenerate samples (zeroed/uninitialised cached transforms) so
        // the caller falls back to bounds/root instead of collapsing to a point.
        float minZ = 1e9f, maxZ = -1e9f, minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
        for (int k = 0; k < kEspMaxBones; ++k) {
            if (!out.valid[k]) continue;
            minX = std::min(minX, out.pos[k][0]); maxX = std::max(maxX, out.pos[k][0]);
            minY = std::min(minY, out.pos[k][1]); maxY = std::max(maxY, out.pos[k][1]);
            minZ = std::min(minZ, out.pos[k][2]); maxZ = std::max(maxZ, out.pos[k][2]);
        }
        const float spanX = maxX - minX, spanY = maxY - minY, spanZ = maxZ - minZ;
        if (std::max(spanX, std::max(spanY, spanZ)) < 25.0f) {
            out = SkeletonPose{};
            return false;
        }
    }
    // Compact valid key bones into dense slots. Sparse key holes (non-standard
    // skeletons or failed bone reads) otherwise leave zeroed slots between
    // valid entries while boneCount only counts valid ones, truncating the
    // skeleton and pointing parent links at the wrong slots.
    {
        float packedPos[kEspMaxBones][3] = {};
        signed char packedParent[kEspMaxBones];
        signed char oldToNew[kEspMaxBones];
        for (int i = 0; i < kEspMaxBones; ++i) {
            packedParent[i] = -1;
            oldToNew[i] = -1;
        }
        int packed = 0;
        for (int k = 0; k < kEspMaxBones; ++k) {
            if (!out.valid[k]) continue;
            oldToNew[k] = static_cast<signed char>(packed);
            for (int i = 0; i < 3; ++i) packedPos[packed][i] = out.pos[k][i];
            ++packed;
        }
        for (int k = 0; k < kEspMaxBones; ++k) {
            if (oldToNew[k] < 0) continue;
            const int p = int(out.parent[k]);
            packedParent[oldToNew[k]] =
                    (p >= 0 && p < kEspMaxBones && oldToNew[p] >= 0) ? oldToNew[p] : -1;
        }
        auto copyPacked = [&](int k, double dst[3]) {
            const int idx = oldToNew[k];
            for (int i = 0; i < 3; ++i) dst[i] = packedPos[idx][i];
        };
        out.hasHead = oldToNew[kRoleHead] >= 0;
        if (out.hasHead) copyPacked(kRoleHead, out.head);
        out.hasNeck = oldToNew[kRoleNeck] >= 0;
        if (out.hasNeck) copyPacked(kRoleNeck, out.neck);
        out.hasChest = oldToNew[kRoleChest] >= 0;
        if (out.hasChest) copyPacked(kRoleChest, out.chest);
        out.hasPelvis = oldToNew[kRolePelvis] >= 0;
        if (out.hasPelvis) copyPacked(kRolePelvis, out.pelvis);
        out.hasHand[0] = oldToNew[kRoleHandL] >= 0;
        if (out.hasHand[0]) copyPacked(kRoleHandL, out.hand[0]);
        out.hasHand[1] = oldToNew[kRoleHandR] >= 0;
        if (out.hasHand[1]) copyPacked(kRoleHandR, out.hand[1]);
        out.hasFoot[0] = oldToNew[kRoleFootL] >= 0;
        if (out.hasFoot[0]) copyPacked(kRoleFootL, out.foot[0]);
        out.hasFoot[1] = oldToNew[kRoleFootR] >= 0;
        if (out.hasFoot[1]) copyPacked(kRoleFootR, out.foot[1]);
        for (int i = 0; i < kEspMaxBones; ++i) {
            out.valid[i] = i < packed;
            out.parent[i] = i < packed ? packedParent[i] : -1;
            for (int j = 0; j < 3; ++j) out.pos[i][j] = i < packed ? packedPos[i][j] : 0.f;
        }
        out.boneCount = packed;
    }
    return true;
}

// ---------------------------------------------------------------------------
// Target cache, ESP projection and aim-assist helpers
// ---------------------------------------------------------------------------
bool register_aim_actor_locked(uintptr_t obj) {
    if (g_aimActors.size() >= 64) return false;
    if (!obj || obj == g_localPawn) return false;
    if (g_aimActorPtrs.find(obj) != g_aimActorPtrs.end()) return false;
    const uintptr_t cls = obj_class_locked(obj);
    if (!cls) return false;
    int kind = 0;
    auto it = g_actorClassFilter.find(cls);
    if (it != g_actorClassFilter.end()) {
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
        if (g_actorClassFilter.size() < 16384) g_actorClassFilter.emplace(cls, kind);
    }
    if (!kind) return false;
    std::string on;
    if (obj_name_locked(obj, on) && on.rfind("Default__", 0) == 0) return false;
    AimActor a;
    a.actor = obj;
    a.cls = cls;
    if (!read_object_property_locked(obj, "RootComponent", a.root) || !obj_valid_locked(a.root)) return false;
    a.rootCls = obj_class_locked(a.root);
    uintptr_t p = 0;
    if (read_object_property_locked(obj, "HeadCamera", p) && obj_valid_locked(p)) {
        a.head = p;
        a.headCls = obj_class_locked(p);
    }
    if (read_object_property_locked(obj, "PlayerState", p) && obj_valid_locked(p)) a.ps = p;
    if (read_object_property_locked(obj, "HealthComponent", p) && obj_valid_locked(p)) {
        a.healthComp = p;
        a.healthCls = obj_class_locked(p);
    }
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
            a.teamCls = obj_class_locked(a.ps);
        }
    }
    if (a.teamOff < 0) {
        FieldInfo f;
        if (find_property_locked(obj_class_locked(obj), "TeamId", f) && f.className == "IntProperty") {
            a.teamObj = obj;
            a.teamOff = f.offset;
            a.teamCls = cls;
        }
    }
    if (a.healthComp) {
        FieldInfo f;
        const uintptr_t hcls = obj_class_locked(a.healthComp);
        if (find_property_locked(hcls, "Health", f) && f.className == "FloatProperty")
            a.healthOff = f.offset;
        if (find_property_locked(hcls, "MaxHealth", f) && f.className == "FloatProperty")
            a.maxHealthOff = f.offset;
        if (find_property_locked(hcls, "bDead", f) && f.className == "BoolProperty") a.deadOff = f.offset;
    }
    // Character movement component for the OP enemy modifiers (freeze and
    // gravity). Validate it through its class name before caching offsets.
    {
        uintptr_t mv = 0;
        auto validMove = [&](uintptr_t cand) -> bool {
            if (!cand || !obj_valid_locked(cand)) return false;
            std::string mcn;
            return obj_class_name_locked(cand, mcn) && mcn.find("MovementComponent") != std::string::npos;
        };
        if (read_object_property_locked(obj, "CharacterMovement", mv) && validMove(mv)) {
            a.moveComp = mv;
        } else if (read_object_property_locked(obj, "MovementComponent", mv) && validMove(mv)) {
            a.moveComp = mv;
        }
        if (a.moveComp) {
            FieldInfo f;
            const uintptr_t mcls = obj_class_locked(a.moveComp);
            a.moveCls = mcls;
            if (find_property_locked(mcls, "MaxWalkSpeed", f) && f.className == "FloatProperty")
                a.walkOff = f.offset;
            if (find_property_locked(mcls, "MaxWalkSpeedCrouched", f) && f.className == "FloatProperty")
                a.crouchOff = f.offset;
            if (find_property_locked(mcls, "GravityScale", f) && f.className == "FloatProperty")
                a.gravOff = f.offset;
        }
    }
    // Resolve the pawn's avatar skeletal mesh so ESP can sample real bone
    // transforms. Ghost/spectator pawns legitimately have no avatar.
    uintptr_t av = 0;
    if (read_object_property_locked(obj, "AvatarComp", av) && obj_valid_locked(av)) a.avatarComp = av;
    if (!a.avatarComp && read_object_property_locked(obj, "Mesh", av) && obj_valid_locked(av) &&
        is_a_locked(av, "SkinnedMeshComponent"))
        a.avatarComp = av;
    if (!a.avatarComp && read_object_property_locked(obj, "Avatar", av) && obj_valid_locked(av) &&
        is_a_locked(av, "SkinnedMeshComponent"))
        a.avatarComp = av;
    if (a.avatarComp) {
        FieldInfo f;
        const uintptr_t acls = obj_class_locked(a.avatarComp);
        a.avatarCls = acls;
        if (find_property_locked(acls, "CachedComponentSpaceTransforms", f) && f.className == "ArrayProperty")
            a.cachedCompOff = f.offset;
        if (find_property_locked(acls, "CachedWorldOrLocalSpaceBounds", f) && f.className == "StructProperty")
            a.boundsOff = f.offset;
        // CachedWorldOrLocalSpaceBounds is world-space only while this bit is
        // set; otherwise it is component-local and must be transformed by the
        // avatar component before use as world-space head/feet.
        if (find_property_locked(acls, "bCachedWorldSpaceBoundsUpToDate", f) && f.className == "BoolProperty") {
            u8 byteOff = 0, mask = 0;
            if (read_val<u8>(f.addr + 0x79, byteOff, false) && read_val<u8>(f.addr + 0x7a, mask, false) &&
                mask) {
                a.boundsWorldFlagOff = f.offset;
                a.boundsWorldByteOff = byteOff;
                a.boundsWorldMask = mask;
            }
        }
        uintptr_t skm = 0;
        if (read_object_property_locked(a.avatarComp, "SkeletalMesh", skm) && obj_valid_locked(skm) &&
            build_ref_skeleton_cache_locked(skm, a.skel)) {
            a.skm = skm;
            a.hasSkel = true;
        }
    }
    g_aimActorPtrs.insert(obj);
    g_aimActors.push_back(std::move(a));
    return true;
}

// Incremental target discovery: each call validates cached pawns, scans a
// small tail window for freshly spawned actors and sweeps a bounded slice of
// GObjects. This replaces the old 80k-object full scan every 30 ticks, which
// produced visible hitches while ESP/Aimbot were active.
void scan_aim_actors_locked() {
    if (!g_objects.ok || !g_layout.valid) return;
    for (size_t i = 0; i < g_aimActors.size();) {
        AimActor& a = g_aimActors[i];
        bool stale = !obj_valid_locked(a.actor) || obj_class_locked(a.actor) != a.cls ||
                     !same_object_class_locked(a.root, a.rootCls) ||
                     (a.head && !same_object_class_locked(a.head, a.headCls)) ||
                     (a.healthComp && !same_object_class_locked(a.healthComp, a.healthCls)) ||
                     (a.moveComp && !same_object_class_locked(a.moveComp, a.moveCls)) ||
                     (a.avatarComp && !same_object_class_locked(a.avatarComp, a.avatarCls));
        if (stale) {
            g_aimActorPtrs.erase(a.actor);
            g_aimActors.erase(g_aimActors.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    }
    const i32 num = g_objects.numElements;
    if (num <= 0) {
        g_nextAimScanTick = g_ticks.load() + 1u;
        return;
    }
    const bool bootstrapping = g_aimActors.empty();
    const i32 tail = std::min<i32>(num, 192);
    for_each_object_range_locked(num - tail, num, [&](uintptr_t obj) {
        if (g_aimActors.size() < 64) register_aim_actor_locked(obj);
    });
    // Spend a larger slice when the list is still empty so targets appear
    // promptly after enabling ESP/Aimbot; once populated, a rolling sweep keeps
    // the average cost low while still catching recycled object slots.
    const i32 budget = bootstrapping ? 4096 : 384;
    if (g_aimSweepCursor < 0 || g_aimSweepCursor >= num) g_aimSweepCursor = 0;
    const i32 begin = g_aimSweepCursor;
    const i32 end = std::min<i32>(num, begin + budget);
    for_each_object_range_locked(begin, end, [&](uintptr_t obj) {
        if (g_aimActors.size() < 64) register_aim_actor_locked(obj);
    });
    g_aimSweepCursor = end >= num ? 0 : end;
    g_nextAimScanTick = g_ticks.load() + (bootstrapping ? 1u : 4u);
}

double g_aimLeadSpeed = 15000.0;  // cm/s, refreshed from owned bullets

void refresh_targets_locked() {
    // The aim FOV ring shares the ESP eye-mapping camera, so it keeps the
    // camera refresh alive even when Player ESP itself is off.
    const bool needEsp = toggle_locked("visuals_esp") || toggle_locked("combat_aimfovcircle");
    const bool needAim = toggle_locked("combat_aimbot");
    g_camValid = false;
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
    for (int i = 0; i < 3; ++i) g_camT[i] = camT[i];
    for (int i = 0; i < 4; ++i) g_camQ[i] = camQ[i];
    g_camValid = true;
    double camFwd[3] = {1, 0, 0}, camRight[3] = {0, 1, 0}, camUp[3] = {0, 0, 1};
    {
        const double ax[3] = {1, 0, 0}, ay[3] = {0, 1, 0}, az[3] = {0, 0, 1};
        quat_rotate(camQ, ax, camFwd);
        quat_rotate(camQ, ay, camRight);
        quat_rotate(camQ, az, camUp);
    }
    auto view_angle = [&](const double p[3]) -> float {
        const double vx = p[0] - camT[0], vy = p[1] - camT[1], vz = p[2] - camT[2];
        const double l = std::sqrt(vx * vx + vy * vy + vz * vz);
        if (l < 1e-3) return 180.f;
        double d = (vx * camFwd[0] + vy * camFwd[1] + vz * camFwd[2]) / l;
        d = std::clamp(d, -1.0, 1.0);
        return float(std::acos(d) * 180.0 / 3.14159265358979323846);
    };
    if (g_localTeam.pawn != g_localPawn || g_localTeam.ps != g_localPs) {
        g_localTeam = LocalTeamCache{};
        g_localTeam.pawn = g_localPawn;
        g_localTeam.ps = g_localPs;
        FieldInfo f;
        if (g_localPawn && find_property_locked(obj_class_locked(g_localPawn), "TeamId", f) &&
            f.className == "IntProperty")
            g_localTeam.pawnOff = f.offset;
        if (g_localPs && find_property_locked(obj_class_locked(g_localPs), "TeamId", f) &&
            f.className == "IntProperty")
            g_localTeam.psOff = f.offset;
    }
    int localTeam = -1;
    if (g_localPawn && g_localTeam.pawnOff >= 0) {
        i32 v = -1;
        if (read_i32(g_localPawn + g_localTeam.pawnOff, v)) localTeam = v;
    }
    if (localTeam < 0 && g_localPs && g_localTeam.psOff >= 0) {
        i32 v = -1;
        if (read_i32(g_localPs + g_localTeam.psOff, v)) localTeam = v;
    }
    const double espMaxCm =
            needEsp ? std::clamp(double(slider_value_locked("visuals_espdistance_limit", 100.f)), 5.0, 300.0) * 100.0
                    : 0.0;
    const double aimMaxCm =
            needAim ? std::clamp(double(slider_value_locked("combat_aimrange", 100.f)), 5.0, 300.0) * 100.0 : 0.0;
    const double maxDistCm = std::max(espMaxCm, aimMaxCm);
    const bool teamColors = toggle_locked("visuals_espteam");
    const int teamMode = team_mode_locked();
    const bool ffa = teamMode == 1;
    const bool forceTeam = teamMode == 2;
    const bool skipDead = toggle_locked("combat_skipdead");
    const bool enemyOnlyEsp = toggle_locked("visuals_espenemyonly");
    const bool hideDeadEsp = toggle_locked("visuals_espnodead");
    const double nowSec = double(std::chrono::duration_cast<std::chrono::microseconds>(
                                        std::chrono::steady_clock::now().time_since_epoch())
                                        .count()) /
                          1e6;
    // Scratch buffers persist across ticks so the active ESP/aim path does not
    // reallocate and re-grow vectors every frame.
    static thread_local std::vector<EspTarget> found;
    static thread_local std::vector<AimPoint> aimFound;
    found.clear();
    aimFound.clear();
    if (found.capacity() < 48) found.reserve(48);
    if (aimFound.capacity() < 32) aimFound.reserve(32);
    for (auto& a : g_aimActors) {
        if (!obj_valid_locked(a.actor) || obj_class_locked(a.actor) != a.cls ||
            !same_object_class_locked(a.root, a.rootCls))
            continue;
        double rootT[3] = {0, 0, 0}, rootQ[4] = {0, 0, 0, 1};
        const bool hasRoot = read_component_transform_locked(a.root, rootT, rootQ);
        double compT[3] = {0, 0, 0}, compQ[4] = {0, 0, 0, 1}, compS[3] = {1, 1, 1};
        const bool avatarOk = a.avatarComp && same_object_class_locked(a.avatarComp, a.avatarCls);
        const bool hasComp = avatarOk && read_component_transform_scale_locked(a.avatarComp, compT, compQ, compS);
        // Coarse distance cull from the root/avatar component before paying for
        // a full skeleton sample. The generous slack covers avatar height and
        // head offsets so in-range targets are never dropped early.
        {
            double coarse[3] = {0, 0, 0};
            bool haveCoarse = false;
            auto take_coarse = [&](const double t[3]) {
                if (!std::isfinite(t[0]) || !std::isfinite(t[1]) || !std::isfinite(t[2])) return;
                if (!haveCoarse) {
                    coarse[0] = t[0];
                    coarse[1] = t[1];
                    coarse[2] = t[2];
                    haveCoarse = true;
                    return;
                }
                const double cdx = coarse[0] - camT[0], cdy = coarse[1] - camT[1], cdz = coarse[2] - camT[2];
                const double tdx = t[0] - camT[0], tdy = t[1] - camT[1], tdz = t[2] - camT[2];
                if (tdx * tdx + tdy * tdy + tdz * tdz < cdx * cdx + cdy * cdy + cdz * cdz) {
                    coarse[0] = t[0];
                    coarse[1] = t[1];
                    coarse[2] = t[2];
                }
            };
            if (hasRoot) take_coarse(rootT);
            if (hasComp) take_coarse(compT);
            if (haveCoarse) {
                const double cdx = coarse[0] - camT[0], cdy = coarse[1] - camT[1], cdz = coarse[2] - camT[2];
                const double coarseCm = std::sqrt(cdx * cdx + cdy * cdy + cdz * cdz);
                if (coarseCm > maxDistCm + 350.0) continue;
            }
        }
        SkeletonPose pose;
        const bool havePose = hasComp && sample_skeleton_locked(a, compT, compQ, compS, pose);

        double headCamT[3] = {0, 0, 0}, headCamQ[4] = {0, 0, 0, 1};
        const bool hasHeadCam =
                a.head && same_object_class_locked(a.head, a.headCls) &&
                read_component_transform_locked(a.head, headCamT, headCamQ);
        double head[3] = {0, 0, 0}, feet[3] = {0, 0, 0};
        bool haveHead = false, haveFeet = false;
        if (havePose && pose.hasHead) {
            for (int i = 0; i < 3; ++i) head[i] = pose.head[i];
            haveHead = true;
        }
        if (havePose && (pose.hasFoot[0] || pose.hasFoot[1])) {
            if (pose.hasFoot[0] && pose.hasFoot[1]) {
                for (int i = 0; i < 3; ++i) feet[i] = 0.5 * (pose.foot[0][i] + pose.foot[1][i]);
            } else {
                const double* f = pose.hasFoot[0] ? pose.foot[0] : pose.foot[1];
                for (int i = 0; i < 3; ++i) feet[i] = f[i];
            }
            if (hasComp) {
                // Foot key bones sit at the ankles (~13 cm above the sole).
                // Project their midpoint onto the avatar-root ground plane
                // along the component up axis so the box bottom reaches the
                // ground without hard-coding a skeleton-specific offset.
                const double localUp[3] = {0, 0, 1};
                double upW[3] = {0, 0, 1};
                quat_rotate(compQ, localUp, upW);
                const double upLen = std::sqrt(upW[0] * upW[0] + upW[1] * upW[1] + upW[2] * upW[2]);
                if (std::isfinite(upLen) && upLen > 0.5) {
                    for (int i = 0; i < 3; ++i) upW[i] /= upLen;
                    const double d = (feet[0] - compT[0]) * upW[0] + (feet[1] - compT[1]) * upW[1] +
                                     (feet[2] - compT[2]) * upW[2];
                    if (std::isfinite(d) && std::fabs(d) < 120.0) {
                        for (int i = 0; i < 3; ++i) feet[i] -= upW[i] * d;
                    }
                }
            }
            haveFeet = true;
        }
        if ((!haveHead || !haveFeet) && avatarOk && a.boundsOff >= 0 && a.boundsWorldFlagOff >= 0 &&
            a.boundsWorldMask) {
            u8 flagByte = 0;
            const bool flagOk =
                    read_val<u8>(a.avatarComp + size_t(a.boundsWorldFlagOff) + size_t(a.boundsWorldByteOff),
                                 flagByte, false);
            const bool worldBounds = (flagByte & a.boundsWorldMask) != 0;
            double origin[3] = {0, 0, 0}, ext[3] = {0, 0, 0};
            if (flagOk && (worldBounds || hasComp) &&
                read_mem(a.avatarComp + size_t(a.boundsOff), origin, sizeof(origin)) &&
                read_mem(a.avatarComp + size_t(a.boundsOff) + 24, ext, sizeof(ext))) {
                const bool ok = std::isfinite(origin[0]) && std::isfinite(origin[1]) && std::isfinite(origin[2]) &&
                                std::isfinite(ext[0]) && std::isfinite(ext[1]) && std::isfinite(ext[2]) &&
                                std::fabs(origin[0]) < 1e8 && std::fabs(origin[1]) < 1e8 &&
                                std::fabs(origin[2]) < 1e8 && ext[2] > 5.0 && ext[2] < 500.0 && ext[0] > 0.5 &&
                                ext[1] > 0.5;
                double center[3] = {origin[0], origin[1], origin[2]};
                double half[3] = {ext[0], ext[1], ext[2]};
                if (ok && !worldBounds) {
                    // Local-space bounds: transform the box corners into world
                    // space and take their AABB. The rotation can tilt the box,
                    // so its world Z half-extent is not simply compS.z * ext.z.
                    double lo[3] = {1e30, 1e30, 1e30}, hi[3] = {-1e30, -1e30, -1e30};
                    bool cornersOk = true;
                    for (int sx = -1; sx <= 1 && cornersOk; sx += 2) {
                        for (int sy = -1; sy <= 1 && cornersOk; sy += 2) {
                            for (int sz = -1; sz <= 1 && cornersOk; sz += 2) {
                                const double lp[3] = {origin[0] + double(sx) * ext[0],
                                                      origin[1] + double(sy) * ext[1],
                                                      origin[2] + double(sz) * ext[2]};
                                const double scaled[3] = {lp[0] * compS[0], lp[1] * compS[1],
                                                          lp[2] * compS[2]};
                                double rel[3] = {0, 0, 0};
                                quat_rotate(compQ, scaled, rel);
                                for (int i = 0; i < 3; ++i) {
                                    const double w = compT[i] + rel[i];
                                    if (!std::isfinite(w) || std::fabs(w) > 1e8) {
                                        cornersOk = false;
                                        break;
                                    }
                                    lo[i] = std::min(lo[i], w);
                                    hi[i] = std::max(hi[i], w);
                                }
                            }
                        }
                    }
                    for (int i = 0; i < 3 && cornersOk; ++i) {
                        center[i] = 0.5 * (lo[i] + hi[i]);
                        half[i] = 0.5 * (hi[i] - lo[i]);
                    }
                    if (!cornersOk)
                        for (int i = 0; i < 3; ++i) half[i] = 0.0;
                }
                const bool worldOk = std::isfinite(center[0]) && std::isfinite(center[1]) &&
                                     std::isfinite(center[2]) && std::isfinite(half[0]) &&
                                     std::isfinite(half[1]) && std::isfinite(half[2]) &&
                                     std::fabs(center[0]) < 1e8 && std::fabs(center[1]) < 1e8 &&
                                     std::fabs(center[2]) < 1e8 && half[0] > 0.5 && half[1] > 0.5 &&
                                     half[2] > 5.0 && half[2] < 500.0;
                if (ok && worldOk) {
                    if (!haveHead) {
                        head[0] = center[0];
                        head[1] = center[1];
                        head[2] = center[2] + half[2];
                        haveHead = true;
                    }
                    if (!haveFeet) {
                        feet[0] = center[0];
                        feet[1] = center[1];
                        feet[2] = center[2] - half[2];
                        haveFeet = true;
                    }
                }
            }
        }
        if (!haveHead && hasHeadCam) {
            for (int i = 0; i < 3; ++i) head[i] = headCamT[i];
            haveHead = true;
        }
        const double upScale = hasComp ? std::clamp(std::fabs(compS[2]), 0.25, 4.0) : 1.0;
        if (hasComp) {
            if (!haveFeet) {
                for (int i = 0; i < 3; ++i) feet[i] = compT[i];
                haveFeet = true;
            }
            if (!haveHead) {
                for (int i = 0; i < 3; ++i) head[i] = compT[i];
                head[2] += 165.0 * upScale;
                haveHead = true;
            }
        }
        if (hasRoot) {
            if (!haveFeet) {
                for (int i = 0; i < 3; ++i) feet[i] = rootT[i];
                feet[2] -= 85.0 * upScale;
                haveFeet = true;
            }
            if (!haveHead) {
                for (int i = 0; i < 3; ++i) head[i] = rootT[i];
                head[2] += 80.0 * upScale;
                haveHead = true;
            }
        }
        if (!haveHead || !haveFeet) continue;
        const double height = head[2] - feet[2];
        if (!(height > 30.0 * upScale && height < 340.0 * upScale) && hasRoot && !hasComp) {
            for (int i = 0; i < 3; ++i) {
                feet[i] = rootT[i];
                head[i] = rootT[i];
            }
            feet[2] -= 85.0 * upScale;
            head[2] += 80.0 * upScale;
        }
        const double dx = head[0] - camT[0], dy = head[1] - camT[1], dz = head[2] - camT[2];
        const double distCm = std::sqrt(dx * dx + dy * dy + dz * dz);
        if (distCm > maxDistCm || distCm < 10.0) continue;

        int team = -1;
        if (a.teamObj && a.teamOff >= 0 && same_object_class_locked(a.teamObj, a.teamCls)) {
            i32 v = -1;
            if (read_i32(a.teamObj + a.teamOff, v)) team = v;
        }
        const bool sameTeam = forceTeam || (!ffa && localTeam >= 0 && team >= 0 && team == localTeam);
        const bool enemy = forceTeam ? false : (teamColors ? !sameTeam : true);
        const bool teamEnemy = !forceTeam && !sameTeam;
        float hp = 0.f, maxHp = 0.f;
        const bool healthOk = a.healthComp && same_object_class_locked(a.healthComp, a.healthCls);
        if (healthOk && a.healthOff >= 0) read_val(a.healthComp + a.healthOff, hp, false);
        if (healthOk && a.maxHealthOff >= 0) read_val(a.healthComp + a.maxHealthOff, maxHp, false);
        bool dead = false;
        if (healthOk && a.deadOff >= 0) {
            u8 dv = 0;
            if (read_val<u8>(a.healthComp + a.deadOff, dv, false)) dead = dv != 0;
        }
        if (maxHp > 0.f && hp <= 0.f) dead = true;
        if (!std::isfinite(hp)) hp = 0.f;
        if (!std::isfinite(maxHp) || maxHp <= 0.f) maxHp = 100.f;

        EspTarget t{};
        // Box top, head ring, skeleton head and aim head all use the raw head
        // bone position so they stay aligned with each other.
        t.head[0] = float(head[0]);
        t.head[1] = float(head[1]);
        t.head[2] = float(head[2]);
        t.feet[0] = float(feet[0]);
        t.feet[1] = float(feet[1]);
        t.feet[2] = float(feet[2]);
        t.distance = float(distCm / 100.0);
        t.health = hp;
        t.maxHealth = maxHp;
        t.team = team;
        t.enemy = enemy;
        t.dead = dead;
        std::snprintf(t.name, sizeof(t.name), "%s", a.name.empty() ? "Player" : a.name.c_str());
        if (havePose && pose.boneCount > 0) {
            t.boneCount = std::min(pose.boneCount, kEspMaxBones);
            for (int k = 0; k < kEspMaxBones; ++k) {
                t.bones[k].parent = pose.valid[k] ? pose.parent[k] : -1;
                t.bones[k].pos[0] = pose.pos[k][0];
                t.bones[k].pos[1] = pose.pos[k][1];
                t.bones[k].pos[2] = pose.pos[k][2];
            }
        }
        if (needEsp && distCm <= espMaxCm && !(enemyOnlyEsp && !teamEnemy) && !(hideDeadEsp && dead))
            found.push_back(t);

        if (!needAim || distCm > aimMaxCm) continue;
        if (skipDead && dead) continue;
        AimPoint ap;
        for (int i = 0; i < 3; ++i) {
            ap.pos[i] = head[i];
            ap.pts[0][i] = head[i];
            auto interp = [&](double t) { return head[i] + (feet[i] - head[i]) * t; };
            ap.pts[1][i] = pose.hasNeck ? pose.neck[i] : interp(0.10);
            ap.pts[2][i] = pose.hasChest ? pose.chest[i] : interp(0.28);
            ap.pts[3][i] = pose.hasPelvis ? pose.pelvis[i] : interp(0.52);
        }
        if (a.hasPrev) {
            const double dt = nowSec - a.lastTick;
            if (dt > 0.001 && dt < 0.5) {
                double vx = (head[0] - a.prevHead[0]) / dt;
                double vy = (head[1] - a.prevHead[1]) / dt;
                double vz = (head[2] - a.prevHead[2]) / dt;
                const double sp = std::sqrt(vx * vx + vy * vy + vz * vz);
                if (sp > 4000.0) {
                    vx = vy = vz = 0.0;
                }
                a.vel[0] = a.vel[0] * 0.45 + vx * 0.55;
                a.vel[1] = a.vel[1] * 0.45 + vy * 0.55;
                a.vel[2] = a.vel[2] * 0.45 + vz * 0.55;
            }
        }
        for (int i = 0; i < 3; ++i) a.prevHead[i] = head[i];
        a.lastTick = nowSec;
        a.hasPrev = true;
        for (int i = 0; i < 3; ++i) ap.vel[i] = a.vel[i];
        ap.distance = t.distance;
        ap.health = hp;
        ap.enemy = teamEnemy;
        ap.dead = dead;
        ap.actor = a.actor;
        ap.healthComp = a.healthComp;
        ap.healthCls = a.healthCls;
        ap.healthOff = a.healthOff;
        ap.maxHealthOff = a.maxHealthOff;
        ap.deadOff = a.deadOff;
        for (int b = 0; b < 4; ++b) ap.angles[b] = view_angle(ap.pts[b]);
        aimFound.push_back(ap);
    }
    std::sort(found.begin(), found.end(), [](const EspTarget& a, const EspTarget& b) {
        return a.distance < b.distance;
    });
    if (found.size() > 48) found.resize(48);
    g_espTargets.assign(found.begin(), found.end());
    g_aimPoints.assign(aimFound.begin(), aimFound.end());
}

bool aim_point_dead_locked(const AimPoint& ap) {
    if (ap.dead) return true;
    if (!ap.healthComp || !ap.healthCls || !same_object_class_locked(ap.healthComp, ap.healthCls))
        return false;
    bool dead = false;
    if (ap.deadOff >= 0) {
        u8 dv = 0;
        if (read_val<u8>(ap.healthComp + size_t(ap.deadOff), dv, false) && dv) dead = true;
    }
    if (ap.healthOff >= 0 && ap.maxHealthOff >= 0) {
        float hp = 0.f, maxHp = 0.f;
        if (read_val<float>(ap.healthComp + size_t(ap.healthOff), hp, false) &&
            read_val<float>(ap.healthComp + size_t(ap.maxHealthOff), maxHp, false) &&
            std::isfinite(hp) && maxHp > 0.f && hp <= 0.f)
            dead = true;
    }
    return dead;
}

bool pick_aim_point_locked(double out[3]) {
    if (g_aimPoints.empty()) return false;
    const double fovDeg = std::clamp(double(slider_value_locked("combat_aimbotfov", 25.f)), 1.0, 360.0);
    const bool aim360 = fovDeg >= 180.0;
    const double rangeM = std::clamp(double(slider_value_locked("combat_aimrange", 100.f)), 5.0, 300.0);
    int boneIdx = 0;
    if (const ModState* s = state_locked("combat_aimbone")) boneIdx = std::clamp(s->cycle, 0, 3);
    int priority = 0;
    if (const ModState* s = state_locked("combat_aimpriority")) priority = std::clamp(s->cycle, 0, 2);
    const bool skipDead = toggle_locked("combat_skipdead");
    const bool lead = toggle_locked("combat_aimlead");
    const double leadSpeed = g_aimLeadSpeed > 1000.0 ? g_aimLeadSpeed : 15000.0;
    const double leadFactor = double(std::clamp(slider_value_locked("combat_aimleadfactor", 1.f), 0.f, 3.f));
    const AimPoint* bestAp = nullptr;
    double bestScore = 1e9;
    for (const auto& ap : g_aimPoints) {
        if (!ap.enemy) continue;
        if (skipDead && aim_point_dead_locked(ap)) continue;
        if (!std::isfinite(ap.distance) || ap.distance > rangeM) continue;
        const float ang = ap.angles[boneIdx];
        if (!std::isfinite(ang)) continue;
        // OP 360 Aim ignores the Aimbot FOV cone entirely and defaults to
        // nearest-distance scoring anywhere around the local player.
        if (!aim360 && ang > fovDeg) continue;
        double score = double(ang);
        if (priority == 1) {
            score = double(ap.distance) + double(ang) * 0.0001;
        } else if (priority == 2) {
            const double hp = std::isfinite(ap.health) ? double(ap.health) : 1e6;
            score = hp + double(ang) * 0.0001;
        } else if (aim360) {
            score = double(ap.distance) + double(ang) * 0.0001;
        }
        if (score >= bestScore) continue;
        bestScore = score;
        bestAp = &ap;
    }
    if (!bestAp) return false;
    for (int i = 0; i < 3; ++i) out[i] = bestAp->pts[boneIdx][i];
    if (lead) {
        const double dx = out[0] - g_camT[0], dy = out[1] - g_camT[1], dz = out[2] - g_camT[2];
        const double dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        const double tof = std::clamp(dist / leadSpeed, 0.0, 0.25) * leadFactor;
        out[0] += bestAp->vel[0] * tof;
        out[1] += bestAp->vel[1] * tof;
        out[2] += bestAp->vel[2] * tof;
    }
    return true;
}

bool trigger_held_locked() {
    float ratio = 0.f;
    if (g_rightCtrl && g_hasTriggerRatio && obj_valid_locked(g_rightCtrl)) {
        float v = 0.f;
        if (read_val(g_rightCtrl + g_fTriggerRatio.offset, v, false)) ratio = std::max(ratio, v);
    }
    if (g_leftCtrl && g_hasLeftTriggerRatio && obj_valid_locked(g_leftCtrl)) {
        float v = 0.f;
        if (read_val(g_leftCtrl + g_fLeftTriggerRatio.offset, v, false)) ratio = std::max(ratio, v);
    }
    return ratio > 0.08f;
}

// Fire-time aim override. Called from the Frida hook on the authoritative
// bullet-spawn path (PavlovPlayerController UFunction at libUnreal.so+0x4667e68)
// before it transforms params+0x08 from avatar-local space into the world-space
// HitLocation. Redirecting this vector makes the authoritative round spawn aimed
// at the target instead of racing a per-tick Velocity rewrite after the fact.
bool fire_aim_override_locked(uintptr_t pc, uintptr_t params) {
    ++g_fireCalls;
    const bool aim = toggle_locked("combat_aimbot");
    if (!aim || !params) return false;
    if (!g_objects.ok || !g_layout.valid || !g_localPc || !g_localPawn) return false;
    u64 paramPawn = 0;
    if (!read_u64(params, paramPawn) || !paramPawn) return false;
    if (uintptr_t(paramPawn) != g_localPawn) return false;
    ++g_fireLocal;
    if (toggle_locked("combat_aimtriggeronly") && !trigger_held_locked()) return false;
    double target[3] = {0, 0, 0};
    if (!pick_aim_point_locked(target)) {
        ++g_fireNoTarget;
        return false;
    }
    uintptr_t avatar = 0;
    FieldInfo af;
    if (find_property_locked(obj_class_locked(g_localPawn), "Avatar", af) && af.className == "ObjectProperty") {
        u64 v = 0;
        if (read_u64(g_localPawn + size_t(af.offset), v)) avatar = uintptr_t(v);
    }
    if (!avatar || !obj_valid_locked(avatar)) {
        if (!read_object_property_locked(g_localPawn, "Avatar", avatar) || !obj_valid_locked(avatar)) avatar = 0;
    }
    if (!avatar) avatar = g_rootComp;
    double at[3] = {0, 0, 0}, aq[4] = {0, 0, 0, 1}, as[3] = {1, 1, 1};
    if (!read_component_transform_scale_locked(avatar, at, aq, as)) return false;
    const double delta[3] = {target[0] - at[0], target[1] - at[1], target[2] - at[2]};
    const double invQ[4] = {-aq[0], -aq[1], -aq[2], aq[3]};
    double local[3] = {0, 0, 0};
    quat_rotate(invQ, delta, local);
    for (int i = 0; i < 3; ++i) {
        const double s = std::fabs(as[i]) > 1e-4 ? as[i] : 1.0;
        local[i] /= s;
    }
    const double n2 = local[0] * local[0] + local[1] * local[1] + local[2] * local[2];
    if (!(n2 > 100.0) || !std::isfinite(n2)) return false;
    if (!write_mem_doubles(params + 8, local)) return false;
    ++g_fireApplied;
    if (g_fireApplied <= 4 || (g_fireApplied % 25) == 0) {
        PV_SDK_LOG("fire aim applied #%d: target=(%.0f,%.0f,%.0f) local=(%.1f,%.1f,%.1f) pc=0x%llx", g_fireApplied,
                   target[0], target[1], target[2], local[0], local[1], local[2], (unsigned long long) pc);
    }
    return true;
}

// ---------------------------------------------------------------------------
// Projectile (VRBullet) reflection cache and per-bullet edits
// ---------------------------------------------------------------------------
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
        info.effectScaleOff = off("EffectScale", "FloatProperty");
        info.slowOff = off("bShouldSlow", "BoolProperty");
        info.gunClassOff = off("GunClass", "ClassProperty");
        info.rootOff = off("RootComponent", "ObjectProperty");
    }
    if (g_bulletClassCache.size() >= 4096) {
        static thread_local BulletClassInfo overflow;
        overflow = info;
        return overflow;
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
    if (g_projVelOffCache.size() < 4096) g_projVelOffCache[cls] = off;
    return off;
}

i32 projectile_gravity_offset_locked(uintptr_t moveObj) {
    const uintptr_t cls = obj_class_locked(moveObj);
    auto it = g_projGravityOffCache.find(cls);
    if (it != g_projGravityOffCache.end()) return it->second;
    FieldInfo f;
    i32 off = -1;
    if (find_property_locked(cls, "ProjectileGravityScale", f) && f.className == "FloatProperty") off = f.offset;
    if (g_projGravityOffCache.size() < 4096) g_projGravityOffCache[cls] = off;
    return off;
}

bool pointer_is_local_owner_locked(uintptr_t o) {
    if (!o) return false;
    return o == g_localPawn || o == g_localPc || o == g_localPs || o == g_rightCtrl || o == g_leftCtrl ||
           o == g_heldGun || o == g_heldItem || o == g_healthComp || o == g_headCam || o == g_rootComp;
}

// VRBullet.Shooter is assigned by the game to whichever local object fired the
// round (pawn, controller, gun item or component). Match all of those links
// instead of only the pawn pointer.
bool is_local_bullet_owner_locked(uintptr_t shooter) {
    if (!shooter) return false;
    if (pointer_is_local_owner_locked(shooter)) return true;
    if (!obj_valid_locked(shooter)) return false;
    uintptr_t o = shooter;
    for (int d = 0; d < 45; ++d) {
        u64 outer = 0;
        if (!read_u64(o + kObjOuterOff, outer) || !outer) break;
        o = uintptr_t(outer);
        if (pointer_is_local_owner_locked(o)) return true;
    }
    for (const char* p : {"Controller", "Owner", "Parent", "Instigator", "Pawn", "Shooter"}) {
        uintptr_t v = 0;
        if (read_object_property_locked(shooter, p, v)) {
            if (pointer_is_local_owner_locked(v)) return true;
            if (obj_valid_locked(v)) {
                u64 outer = 0;
                if (read_u64(v + kObjOuterOff, outer) && pointer_is_local_owner_locked(uintptr_t(outer))) return true;
            }
        }
    }
    // Any controller owned by our player controller or pawn is local.
    if (is_a_locked(shooter, "Controller")) {
        for (const char* p : {"Pawn", "Owner", "Character"}) {
            uintptr_t v = 0;
            if (read_object_property_locked(shooter, p, v) && (v == g_localPawn || v == g_localPc)) return true;
        }
        u64 outer = 0;
        if (read_u64(shooter + kObjOuterOff, outer) &&
            (uintptr_t(outer) == g_localPawn || uintptr_t(outer) == g_localPc))
            return true;
    }
    // The held gun's own owner/controller links pointing back at the shooter.
    if (g_heldGun && obj_valid_locked(g_heldGun)) {
        for (const char* p : {"Controller", "Owner", "Parent", "Instigator", "Pawn"}) {
            uintptr_t v = 0;
            if (read_object_property_locked(g_heldGun, p, v) && v == shooter) return true;
        }
        u64 outer = 0;
        if (read_u64(g_heldGun + kObjOuterOff, outer) && uintptr_t(outer) == shooter) return true;
    }
    return false;
}

bool read_bullet_velocity_locked(uintptr_t obj, const BulletClassInfo& bi, double velOut[3], double& speedOut) {
    if (bi.movementOff < 0) return false;
    u64 mv = 0;
    if (!read_u64(obj + bi.movementOff, mv) || !mv) return false;
    const uintptr_t moveObj = uintptr_t(mv);
    if (!obj_valid_locked(moveObj)) return false;
    const i32 velOff = projectile_velocity_offset_locked(moveObj);
    if (velOff < 0) return false;
    double vel[3] = {0, 0, 0};
    if (!read_mem(moveObj + velOff, vel, sizeof(vel))) return false;
    const double speed = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
    if (!(speed > 100.0) || !std::isfinite(speed)) return false;
    velOut[0] = vel[0];
    velOut[1] = vel[1];
    velOut[2] = vel[2];
    speedOut = speed;
    return true;
}

// Decide whether a live VRBullet belongs to the local player. The primary
// check follows VRBullet.Shooter through owner/outer/controller links; if the
// game leaves Shooter empty we fall back to the bullet's Owner/Instigator and,
// last, a same-class held weapon whose round is still right next to us.
bool bullet_is_local_locked(uintptr_t obj, const BulletClassInfo& bi) {
    if (bi.shooterOff >= 0) {
        u64 shooter = 0;
        if (read_u64(obj + bi.shooterOff, shooter) && shooter) {
            const bool local = is_local_bullet_owner_locked(uintptr_t(shooter));
            if (local || g_bulletShooterCls.empty() || g_bulletLocalShooterCls.empty()) {
                if (!obj_valid_locked(uintptr_t(shooter))) {
                    if (g_bulletShooterCls.empty()) g_bulletShooterCls = "invalid";
                } else {
                    std::string sc;
                    if (obj_class_name_locked(uintptr_t(shooter), sc)) {
                        if (local && g_bulletLocalShooterCls.empty()) g_bulletLocalShooterCls = sc;
                        if (g_bulletShooterCls.empty()) g_bulletShooterCls = sc;
                    }
                }
            }
            if (local) return true;
        }
    }
    for (const char* p : {"Owner", "Instigator"}) {
        uintptr_t v = 0;
        if (read_object_property_locked(obj, p, v) && is_local_bullet_owner_locked(v)) return true;
    }
    if (g_heldGun && obj_valid_locked(g_heldGun) && bi.gunClassOff >= 0 && bi.rootOff >= 0) {
        u64 gc = 0, root = 0;
        if (!read_u64(obj + bi.gunClassOff, gc) || !gc) return false;
        const uintptr_t heldCls = obj_class_locked(g_heldGun);
        if (uintptr_t(gc) != heldCls) return false;
        if (g_bulletGunCls.empty()) {
            std::string gcn;
            if (obj_class_name_locked(heldCls, gcn)) g_bulletGunCls = gcn;
        }
        if (!read_u64(obj + bi.rootOff, root) || !root || !obj_valid_locked(uintptr_t(root))) return false;
        double bt[3] = {0, 0, 0}, bq[4] = {0, 0, 0, 1}, lt[3] = {0, 0, 0}, lq[4] = {0, 0, 0, 1};
        if (!read_component_transform_locked(uintptr_t(root), bt, bq)) return false;
        if (!read_component_transform_locked(g_rootComp, lt, lq)) return false;
        const double dx = bt[0] - lt[0], dy = bt[1] - lt[1], dz = bt[2] - lt[2];
        if (dx * dx + dy * dy + dz * dz < 250.0 * 250.0) return true;
    }
    return false;
}

bool cached_bullet_is_local_locked(CachedBullet& cb, const BulletClassInfo& bi) {
    const unsigned t = g_ticks.load();
    if (cb.localMemoTick == t) return cb.localMemo != 0;
    cb.localMemo = bullet_is_local_locked(cb.obj, bi) ? 1 : 0;
    cb.localMemoTick = t;
    return cb.localMemo != 0;
}

void action_refill_ammo_now_locked() {
    const uintptr_t gun = find_held_gun_locked(true);
    if (!gun || !obj_valid_locked(gun)) {
        PV_SDK_LOG("refillnow: no held gun found");
        return;
    }
    const uintptr_t mag = resolve_gun_magazine_locked(gun);
    auto read_mag_counts = [](uintptr_t m, int& cur, int& mx) {
        cur = -1;
        mx = -1;
        if (!m || !obj_valid_locked(m)) return;
        const uintptr_t mcls = obj_class_locked(m);
        FieldInfo cf, mf;
        i32 c = 0, mxx = 0;
        if (find_property_locked(mcls, "Bullets", cf) && cf.className == "IntProperty" && cf.offset >= 0 &&
            read_i32(m + size_t(cf.offset), c))
            cur = c;
        if (find_property_locked(mcls, "MaxBullets", mf) && mf.className == "IntProperty" &&
            mf.offset >= 0 && read_i32(m + size_t(mf.offset), mxx))
            mx = mxx;
    };
    int before = -1, beforeMax = -1;
    read_mag_counts(mag, before, beforeMax);
    apply_ammo_locked(gun);
    int after = -1, afterMax = -1;
    read_mag_counts(mag, after, afterMax);
    PV_SDK_LOG("refillnow: gun=%p mag=%p bullets=%d/%d -> %d/%d", (void*)gun, (void*)mag, before, beforeMax,
               after, afterMax);
}

void action_kill_nearest_locked() {
    if (!g_localPc || !g_localPawn || !obj_valid_locked(g_localPc) || !obj_valid_locked(g_localPawn)) {
        PV_SDK_LOG("killnearest: local pawn unavailable");
        return;
    }
    const int localRole = actor_role_locked(g_localPawn);
    if (localRole != 3) {
        PV_SDK_LOG("killnearest: host/offline only (local Role=%d, need ROLE_Authority=3); not attempting",
                   localRole);
        return;
    }
    double origin[3] = {0, 0, 0};
    bool haveOrigin = false;
    if (g_camValid) {
        for (int i = 0; i < 3; ++i) origin[i] = g_camT[i];
        haveOrigin = true;
    } else {
        double q[4] = {0, 0, 0, 1};
        if (g_headCam && read_component_transform_locked(g_headCam, origin, q)) {
            haveOrigin = true;
        } else if (g_rootComp && read_component_transform_locked(g_rootComp, origin, q)) {
            origin[2] += 64.0;
            haveOrigin = true;
        }
    }
    if (!haveOrigin) {
        PV_SDK_LOG("killnearest: camera transform unavailable");
        return;
    }
    if (!g_objects.ok || !g_layout.valid) return;
    scan_aim_actors_locked();
    auto read_team = [](uintptr_t obj) -> int {
        if (!obj || !obj_valid_locked(obj)) return -1;
        FieldInfo f;
        if (find_property_locked(obj_class_locked(obj), "TeamId", f) && f.className == "IntProperty") {
            i32 v = -1;
            if (read_i32(obj + size_t(f.offset), v)) return int(v);
        }
        return -1;
    };
    int localTeam = read_team(g_localPs);
    if (localTeam < 0) localTeam = read_team(g_localPawn);
    const int teamMode = team_mode_locked();
    if (teamMode == 2) {
        PV_SDK_LOG("killnearest: skipped, Game Teams override is Off");
        return;
    }
    if (teamMode == 0 && localTeam < 0) {
        PV_SDK_LOG("killnearest: local team unavailable with Game Teams override; use FFA override");
        return;
    }
    const AimActor* best = nullptr;
    double bestDistSq = 1e300;
    int skippedTeam = 0, skippedDead = 0, noPose = 0;
    for (const auto& a : g_aimActors) {
        if (!a.actor || a.actor == g_localPawn || !obj_valid_locked(a.actor)) continue;
        if (teamMode == 0) {
            int team = -1;
            if (a.teamObj && a.teamOff >= 0 && obj_valid_locked(a.teamObj)) {
                i32 tv = -1;
                if (read_i32(a.teamObj + size_t(a.teamOff), tv)) team = int(tv);
            }
            if (team < 0) team = read_team(a.ps);
            if (team < 0) team = read_team(a.actor);
            if (team < 0 || team == localTeam) {
                ++skippedTeam;
                continue;
            }
        }
        bool dead = false;
        if (a.healthComp && obj_valid_locked(a.healthComp)) {
            if (a.deadOff >= 0) {
                u8 dv = 0;
                if (read_val<u8>(a.healthComp + size_t(a.deadOff), dv, false) && dv) dead = true;
            }
            if (!dead && a.healthOff >= 0) {
                float hp = 0.f;
                if (read_val(a.healthComp + size_t(a.healthOff), hp, false) && hp <= 0.f) dead = true;
            }
        }
        if (dead) {
            ++skippedDead;
            continue;
        }
        if (!a.root || !a.rootCls || obj_class_locked(a.root) != a.rootCls) continue;
        double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1};
        if (!read_component_transform_locked(a.root, t, q)) {
            ++noPose;
            continue;
        }
        const double dx = t[0] - origin[0], dy = t[1] - origin[1], dz = t[2] - origin[2];
        const double d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < bestDistSq) {
            bestDistSq = d2;
            best = &a;
        }
    }
    if (!best || !best->healthComp || !obj_valid_locked(best->healthComp)) {
        PV_SDK_LOG("killnearest: no valid enemy (team_mode=%d skipped_team=%d skipped_dead=%d no_pose=%d)",
                   teamMode, skippedTeam, skippedDead, noPose);
        return;
    }
    const uintptr_t hc = best->healthComp;
    if (best->healthOff < 0) {
        PV_SDK_LOG("killnearest: target health field unresolved for actor=%p", (void*)best->actor);
        return;
    }
    const uintptr_t hcls = obj_class_locked(hc);
    FieldInfo hf, df;
    const bool hasHealth =
        find_property_locked(hcls, "Health", hf) && hf.className == "FloatProperty" && hf.offset >= 0;
    const bool hasDead =
        find_property_locked(hcls, "bDead", df) && df.className == "BoolProperty" && df.offset >= 0;
    auto hc_dead = [&]() {
        bool dead = false;
        if (hasDead) {
            u8 dv = 0;
            if (read_val<u8>(hc + size_t(df.offset), dv, false) && dv) dead = true;
        }
        if (!dead && hasHealth) {
            float hp = 1.f;
            if (read_val(hc + size_t(hf.offset), hp, false) && hp <= 0.f) dead = true;
        }
        return dead;
    };
    bool dispatched = false;
    UFuncInfo kf;
    if (find_ufunction_locked(hcls, "Kill", kf) && kf.parmsSize == 0) {
        alignas(16) u8 kp[16] = {};
        dispatched = call_ufunction_locked(hc, kf, kp, sizeof(kp), "vhealth.kill.nearest");
    }
    const bool killedNative = hc_dead();
    bool fallback = false;
    if (!killedNative) {
        if (hasHealth && write_f32(hc + size_t(hf.offset), 0.f)) fallback = true;
        if (hasDead && write_u8(hc + size_t(df.offset), 1)) fallback = true;
    }
    PV_SDK_LOG("killnearest: actor=%p health=%p dist=%.1fm native=%d dispatched=%d fallback=%d",
               (void*)best->actor, (void*)hc, std::sqrt(bestDistSq), killedNative ? 1 : 0, dispatched ? 1 : 0,
               fallback ? 1 : 0);
}

void action_log_coverage_locked() {
    int bound = 0, resolved = 0, driven = 0;
    auto count = [&](const auto& b) {
        ++bound;
        if (b.resolved) ++resolved;
        if (b.wasDriven) ++driven;
    };
    count(g_bWalk);
    count(g_bCrouch);
    count(g_bGravity);
    count(g_bAirControl);
    count(g_bGroundFriction);
    count(g_bBraking);
    count(g_bFov);
    count(g_bAccel);
    count(g_bMaxFlySpeed);
    count(g_bBrakingFlying);
    count(g_bADSSpeed);
    count(g_bSprintAccel);
    count(g_bHealth);
    count(g_bDamageMul);
    count(g_bSprintMul);
    count(g_bStepHeight);
    count(g_bInstantStop);
    count(g_bSlowMul);
    count(g_bMaxSlow);
    count(g_bHitSlow);
    count(g_bWalkableAngle);
    count(g_bWalkableZ);
    count(g_bFallingFriction);
    count(g_bBrakingFalling);
    count(g_bArmour);
    count(g_bHelmet);
    count(g_bCash);
    count(g_bRespawn);
    count(g_bInvul);
    count(g_bHealthDead);
    count(g_bApplyFallDamage);
    count(g_bGameNoFall);
    count(g_bCheatFlying);
    count(g_bCamClipProtect);
    count(g_bVRPawnCamClip);
    count(g_bOOBEnabled);
    count(g_bUnderPlaySpaceExploit);
    count(g_bVirtualStock);
    count(g_bPlaySpaceKillDelay);
    count(g_bVignetteMul);
    count(g_bVignetteIntensity);
    count(g_bVignetteTarget);
    count(g_bSpawnProt);
    count(g_bFootstepInterval);
    count(g_bMinFootstepInterval);
    count(g_bCrouchedHalfHeight);
    count(g_bAirControlBoost);
    count(g_bFallDamage);
    count(g_bRespawnExtra);
    count(g_bMaxHealth);
    count(g_bHeightOffset);
    count(g_bTeleportFade);
    count(g_bJumpZ);
    count(g_bJumpMax);
    count(g_bRightHanded);
    PV_SDK_LOG("coverage: tracked=%zu active=%d bindings=%d resolved=%d driven=%d movement=%d/%d gun_base=%d "
               "local={%s}",
               g_modStates.size(), active_mod_count_locked(), bound, resolved, driven,
               mapped_movement_count_locked(), kMovementModTotal, g_gunBase.valid ? 1 : 0,
               g_localSummary.c_str());
}

void action_dump_players_locked() {
    if (!g_objects.ok || !g_layout.valid) {
        PV_SDK_LOG("dumpplayers: Unreal object map unavailable");
        return;
    }
    scan_aim_actors_locked();
    int localTeam = -1;
    if (g_localPs && obj_valid_locked(g_localPs)) {
        FieldInfo f;
        if (find_property_locked(obj_class_locked(g_localPs), "TeamId", f) && f.className == "IntProperty") {
            i32 v = -1;
            if (read_i32(g_localPs + size_t(f.offset), v)) localTeam = int(v);
        }
    }
    const int teamMode = team_mode_locked();
    PV_SDK_LOG("dumpplayers: actors=%zu local=%p local_team=%d state=%s", g_aimActors.size(),
               (void*)g_localPawn, localTeam, g_localSummary.c_str());
    int shown = 0;
    for (const auto& a : g_aimActors) {
        if (shown >= 32) break;
        if (!a.actor || !obj_valid_locked(a.actor)) continue;
        std::string cls;
        obj_class_name_locked(a.actor, cls);
        int team = -1;
        if (a.teamObj && a.teamOff >= 0 && obj_valid_locked(a.teamObj)) {
            i32 tv = -1;
            if (read_i32(a.teamObj + size_t(a.teamOff), tv)) team = int(tv);
        }
        if (team < 0 && a.ps && obj_valid_locked(a.ps)) {
            FieldInfo f;
            if (find_property_locked(obj_class_locked(a.ps), "TeamId", f) && f.className == "IntProperty") {
                i32 v = -1;
                if (read_i32(a.ps + size_t(f.offset), v)) team = int(v);
            }
        }
        float hp = -1.f, maxHp = -1.f;
        bool dead = false;
        if (a.healthComp && obj_valid_locked(a.healthComp)) {
            if (a.healthOff >= 0) read_val(a.healthComp + size_t(a.healthOff), hp, false);
            if (a.maxHealthOff >= 0) read_val(a.healthComp + size_t(a.maxHealthOff), maxHp, false);
            if (a.deadOff >= 0) {
                u8 dv = 0;
                if (read_val<u8>(a.healthComp + size_t(a.deadOff), dv, false)) dead = dv != 0;
            }
            if (hp <= 0.f && a.healthOff >= 0) dead = true;
        }
        double t[3] = {0, 0, 0}, q[4] = {0, 0, 0, 1};
        bool havePos = a.root && a.rootCls && obj_valid_locked(a.root) &&
                       obj_class_locked(a.root) == a.rootCls && read_component_transform_locked(a.root, t, q);
        double dist = -1.0;
        if (havePos && g_camValid) {
            const double dx = t[0] - g_camT[0], dy = t[1] - g_camT[1], dz = t[2] - g_camT[2];
            dist = std::sqrt(dx * dx + dy * dy + dz * dz);
        }
        const bool enemy = teamMode == 1 || (teamMode == 0 && team >= 0 && localTeam >= 0 && team != localTeam);
        PV_SDK_LOG("player[%d]: name=%s cls=%s actor=%p team=%d hp=%.0f/%.0f dead=%d enemy=%d dist=%.1fm",
                   shown, a.name.empty() ? "?" : a.name.c_str(), cls.empty() ? "?" : cls.c_str(),
                   (void*)a.actor, team, hp, maxHp, dead ? 1 : 0, enemy ? 1 : 0, dist);
        ++shown;
    }
}

void action_rebind_local_locked() {
    if (!g_objects.ok || !g_layout.valid) {
        PV_SDK_LOG("rebind: Unreal object map unavailable");
        return;
    }
    if (active_mod_count_locked() > 0 || any_driven_locked() || gun_mods_active_locked()) {
        PV_SDK_LOG("rebind: refused while mods are active (active=%d driven=%d gun=%d); disable mods first",
                   active_mod_count_locked(), any_driven_locked() ? 1 : 0, gun_mods_active_locked() ? 1 : 0);
        return;
    }
    clear_local_locked();
    resolve_local_locked();
    g_dirty = true;
    rebuild_report_locked();
    PV_SDK_LOG("rebind: local=%p pawn=%p move=%p health=%p ps=%p summary=%s", (void*)g_localPc,
               (void*)g_localPawn, (void*)g_moveComp, (void*)g_healthComp, (void*)g_localPs,
               g_localSummary.c_str());
    action_log_coverage_locked();
}

void action_dump_held_locked() {
    if (!g_objects.ok || !g_layout.valid) {
        PV_SDK_LOG("dumpheld: UE runtime not ready");
        return;
    }
    const uintptr_t gun = find_held_gun_locked(true);
    if (!gun || !obj_valid_locked(gun)) {
        PV_SDK_LOG("dumpheld: no held gun found");
        return;
    }
    log_object_props_locked(gun, "HeldGun");
    uintptr_t mag = 0;
    if (read_object_property_locked(gun, "Magazine", mag) && obj_valid_locked(mag))
        log_object_props_locked(mag, "HeldMagazine");
    uintptr_t st = 0;
    if (read_object_property_locked(gun, "State", st) && obj_valid_locked(st))
        log_object_props_locked(st, "HeldGunState");
}

void apply_bullet_mods_locked() {
    const bool rage = toggle_locked("op_rage");
    const bool aim = toggle_locked("combat_aimbot");
    const float dmgMul = std::clamp(slider_mul_locked("combat_damage", 1.0f), 1.0f, 25.0f);
    const bool oneShot = toggle_locked("combat_oneshot") || rage;
    const bool pen = toggle_locked("combat_penetration") || rage;
    const float penMul = std::clamp(slider_value_locked("combat_penmul", 1.0f), 0.0f, 10.0f);
    const bool penMulActive = std::fabs(penMul - 1.0f) > 0.001f;
    const float speedMul = std::clamp(slider_value_locked("combat_bulletspeed", 1.0f), 0.25f, 5.0f);
    const float lifeMul = std::clamp(slider_value_locked("combat_bulletlife", 1.0f), 0.5f, 5.0f);
    const float impactMul = std::clamp(slider_value_locked("combat_impactforce", 1.0f), 0.0f, 10.0f);
    const float vehicleMul = std::clamp(slider_value_locked("combat_vehicledamage", 1.0f), 0.25f, 25.0f);
    const bool noDrop = toggle_locked("combat_nobulletdrop");
    const float gravMul = std::clamp(slider_value_locked("combat_bulletgravity", 1.0f), 0.0f, 3.0f);
    const bool gravActive = std::fabs(gravMul - 1.0f) > 0.001f;
    const bool aimTriggerOnly = toggle_locked("combat_aimtriggeronly");
    const bool slowRounds = toggle_locked("combat_slowrounds");
    const float effectScale = std::clamp(slider_value_locked("combat_effectsize", 1.0f), 0.25f, 5.0f);
    const bool effectActive = std::fabs(effectScale - 1.0f) > 0.001f;
    const float strength = std::clamp(slider_value_locked("combat_aimstrength", 1.0f), 0.05f, 1.0f);
    const bool speedActive = std::fabs(speedMul - 1.0f) > 0.001f;
    const bool lifeActive = std::fabs(lifeMul - 1.0f) > 0.001f;
    const bool impactActive = std::fabs(impactMul - 1.0f) > 0.001f;
    const bool vehicleActive = std::fabs(vehicleMul - 1.0f) > 0.001f;
    bool anyDriven = false;
    for (const auto& cb : g_bulletCache) {
        if (cb.speedDriven || cb.gravityDriven || cb.lifeDriven || cb.impactDriven || cb.vehicleDriven ||
            cb.penetrationDriven || cb.effectDriven || cb.slowDriven) {
            anyDriven = true;
            break;
        }
    }
    if (!aim && !oneShot && std::fabs(dmgMul - 1.0f) < 0.001f && !pen && !penMulActive && !speedActive &&
        !lifeActive && !impactActive && !vehicleActive && !noDrop && !gravActive && !slowRounds && !effectActive &&
        !anyDriven) {
        g_bulletCache.clear();
        g_bulletSweepCursor = 0;
        g_nextBulletScanTick = 0;
        g_bulletSeen = g_bulletOwned = g_bulletAimed = 0;
        g_bulletGunCls.clear();
        g_bulletShooterCls.clear();
        g_bulletLocalShooterCls.clear();
        return;
    }
    if (!g_objects.ok || !g_layout.valid) return;

    const bool triggerHeld = trigger_held_locked();

    // Drop bullets that were destroyed or already impacted so the cache stays
    // tiny between incremental scans.
    for (size_t i = 0; i < g_bulletCache.size();) {
        CachedBullet& cb = g_bulletCache[i];
        bool drop = !obj_valid_locked(cb.obj);
        if (!drop) {
            const BulletClassInfo& bi = bullet_info_locked(cb.cls);
            if (!bi.isBullet) {
                drop = true;
            } else if (bi.impactedOff >= 0) {
                u8 impacted = 0;
                if (read_val<u8>(cb.obj + bi.impactedOff, impacted, false) && impacted) drop = true;
            }
        }
        if (drop)
            g_bulletCache.erase(g_bulletCache.begin() + std::ptrdiff_t(i));
        else
            ++i;
    }
    const bool bulletModsActive =
            aim || oneShot || std::fabs(dmgMul - 1.0f) > 0.001f || pen || penMulActive || speedActive ||
            lifeActive || impactActive || vehicleActive || noDrop || gravActive || slowRounds || effectActive;

    // Scan a small tail window plus a bounded rolling slice of GObjects instead
    // of walking all 80k+ objects every tick. Fresh bullets spawn near the end
    // of the object array and are picked up immediately; the rolling cursor
    // catches recycled slots without producing frame spikes. When Aimbot is the
    // only active bullet option, polling GObjects is limited to trigger pulls
    // (or observed authoritative fire calls) because new rounds only exist
    // while firing; existing cached rounds are still steered every tick.
    const bool bulletSettingsActive =
            oneShot || std::fabs(dmgMul - 1.0f) > 0.001f || pen || penMulActive || speedActive ||
            lifeActive || impactActive || vehicleActive || noDrop || gravActive || slowRounds || effectActive;
    static int s_scanFireSeen = 0;
    const bool fireSeen = g_fireCalls != s_scanFireSeen;
    if (fireSeen) s_scanFireSeen = g_fireCalls;
    const bool scanNow = bulletModsActive && (bulletSettingsActive || !aim || triggerHeld || fireSeen);
    if (scanNow) {
        const i32 num = g_objects.numElements;
        if (num > 0) {
            // O(1) duplicate rejection per scan instead of a linear walk over
            // the whole cache for every candidate object.
            static std::unordered_set<uintptr_t> seenScratch;
            seenScratch.clear();
            if (seenScratch.bucket_count() < 1024) seenScratch.reserve(1024);
            for (const auto& old : g_bulletCache) seenScratch.insert(old.obj);
            auto consider = [&](uintptr_t obj) {
                const uintptr_t cls = obj_class_locked(obj);
                if (!cls) return;
                const BulletClassInfo& bi = bullet_info_locked(cls);
                if (!bi.isBullet) return;
                if (g_bulletCache.size() >= 512) return;
                if (!seenScratch.insert(obj).second) return;
                std::string on;
                if (obj_name_locked(obj, on) && on.rfind("Default__", 0) == 0) return;
                CachedBullet cb;
                cb.obj = obj;
                cb.cls = cls;
                g_bulletCache.push_back(cb);
            };
            const i32 tail = std::min<i32>(num, triggerHeld ? 384 : 192);
            for_each_object_range_locked(num - tail, num, consider);
            const i32 budget = triggerHeld ? 1536 : 256;
            if (g_bulletSweepCursor < 0 || g_bulletSweepCursor >= num) g_bulletSweepCursor = 0;
            const i32 begin = g_bulletSweepCursor;
            const i32 end = std::min<i32>(num, begin + budget);
            for_each_object_range_locked(begin, end, consider);
            g_bulletSweepCursor = end >= num ? 0 : end;
        }
    }

    // First pass: identify live local rounds, capture their spawn speed once
    // and average current speed for aim lead.
    int seen = 0, owned = 0;
    double speedSum = 0.0;
    int speedN = 0;
    for (auto& cb : g_bulletCache) {
        const uintptr_t obj = cb.obj;
        if (!obj_valid_locked(obj)) continue;
        const BulletClassInfo& bi = bullet_info_locked(cb.cls);
        if (!bi.isBullet) continue;
        if (bi.impactedOff >= 0) {
            u8 impacted = 0;
            if (read_val<u8>(obj + bi.impactedOff, impacted, false) && impacted) continue;
        }
        ++seen;
        if (!cached_bullet_is_local_locked(cb, bi)) continue;
        ++owned;
        double vel[3] = {0, 0, 0}, speed = 0.0;
        if (read_bullet_velocity_locked(obj, bi, vel, speed)) {
            if (!cb.speedCaptured) {
                cb.baseSpeed = float(speed);
                cb.speedCaptured = true;
            }
            speedSum += speed;
            ++speedN;
        }
    }
    g_bulletSeen = seen;
    g_bulletOwned = owned;
    if (speedN > 0) g_aimLeadSpeed = speedSum / double(speedN);

    double targetPos[3] = {0, 0, 0};
    const bool hasTarget = aim && (!aimTriggerOnly || triggerHeld) && pick_aim_point_locked(targetPos);
    int aimed = 0;
    for (auto& cb : g_bulletCache) {
        const uintptr_t obj = cb.obj;
        if (!obj_valid_locked(obj)) continue;
        const BulletClassInfo& bi = bullet_info_locked(cb.cls);
        if (!bi.isBullet) continue;
        if (bi.impactedOff >= 0) {
            u8 impacted = 0;
            if (read_val<u8>(obj + bi.impactedOff, impacted, false) && impacted) continue;
        }
        if (!cached_bullet_is_local_locked(cb, bi)) continue;
        // VehicleDamage multiplier (captured once per round). Keep this before
        // One Shot Kill's minimum so both can combine cleanly.
        if (bi.vehicleOff >= 0 && (vehicleActive || cb.vehicleDriven)) {
            if (!cb.vehicleCaptured) {
                float base = 0.f;
                if (read_val(obj + bi.vehicleOff, base, false) && std::isfinite(base)) {
                    cb.baseVehicle = base;
                    cb.vehicleCaptured = true;
                }
            }
            if (cb.vehicleCaptured) {
                if (vehicleActive) {
                    write_f32(obj + bi.vehicleOff, cb.baseVehicle * vehicleMul);
                    cb.vehicleDriven = true;
                } else if (cb.vehicleDriven) {
                    write_f32(obj + bi.vehicleOff, cb.baseVehicle);
                    cb.vehicleDriven = false;
                    cb.vehicleCaptured = false;
                }
            }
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
        if (pen && bi.penBoolOff >= 0) {
            u8 v = 0;
            if (read_val<u8>(obj + bi.penBoolOff, v, false) && !v) write_u8(obj + bi.penBoolOff, 1);
        }
        // Penetration: Full Penetration / Rage enforce at least 100, and the
        // Penetration Power slider multiplies each round's captured baseline.
        if (bi.penetrationOff >= 0 && (pen || penMulActive || cb.penetrationDriven)) {
            if (!cb.penetrationCaptured) {
                float base = 0.f;
                if (read_val(obj + bi.penetrationOff, base, false) && std::isfinite(base)) {
                    cb.basePenetration = base;
                    cb.penetrationCaptured = true;
                }
            }
            if (cb.penetrationCaptured) {
                if (pen || penMulActive) {
                    float want = cb.basePenetration * penMul;
                    if (pen) want = std::max(want, 100.f);
                    float cur = 0.f;
                    if (!read_val(obj + bi.penetrationOff, cur, false) || std::fabs(want - cur) > 0.001f)
                        write_f32(obj + bi.penetrationOff, want);
                    cb.penetrationDriven = true;
                } else if (cb.penetrationDriven) {
                    write_f32(obj + bi.penetrationOff, cb.basePenetration);
                    cb.penetrationDriven = false;
                    cb.penetrationCaptured = false;
                }
            }
        }
        // Slowing Rounds: force VRBullet bShouldSlow on local rounds and restore
        // the captured bool baseline if the mod is switched off mid-flight.
        if (bi.slowOff >= 0 && (slowRounds || cb.slowDriven)) {
            if (!cb.slowCaptured) {
                u8 b = 0;
                if (read_val<u8>(obj + bi.slowOff, b, false)) {
                    cb.baseShouldSlow = b != 0;
                    cb.slowCaptured = true;
                }
            }
            if (cb.slowCaptured) {
                if (slowRounds) {
                    u8 cur = 0;
                    if (!read_val<u8>(obj + bi.slowOff, cur, false) || !cur) write_u8(obj + bi.slowOff, 1);
                    cb.slowDriven = true;
                } else if (cb.slowDriven) {
                    write_u8(obj + bi.slowOff, cb.baseShouldSlow ? 1 : 0);
                    cb.slowDriven = false;
                    cb.slowCaptured = false;
                }
            }
        }
        // Impact Effect Scale: scale each local round's EffectScale.
        if (bi.effectScaleOff >= 0 && (effectActive || cb.effectDriven)) {
            if (!cb.effectCaptured) {
                float base = 0.f;
                if (read_val(obj + bi.effectScaleOff, base, false) && std::isfinite(base)) {
                    cb.baseEffectScale = base;
                    cb.effectCaptured = true;
                }
            }
            if (cb.effectCaptured) {
                if (effectActive) {
                    write_f32(obj + bi.effectScaleOff, cb.baseEffectScale * effectScale);
                    cb.effectDriven = true;
                } else if (cb.effectDriven) {
                    write_f32(obj + bi.effectScaleOff, cb.baseEffectScale);
                    cb.effectDriven = false;
                    cb.effectCaptured = false;
                }
            }
        }
        // Per-round lifespan and impact force multipliers (captured once).
        if (bi.maxLifeOff >= 0 && (lifeActive || cb.lifeDriven)) {
            if (!cb.maxLifeCaptured) {
                float base = 0.f;
                if (read_val(obj + bi.maxLifeOff, base, false) && std::isfinite(base) && base > 0.f) {
                    cb.baseMaxLife = base;
                    cb.maxLifeCaptured = true;
                }
            }
            if (cb.maxLifeCaptured) {
                if (lifeActive) {
                    write_f32(obj + bi.maxLifeOff, cb.baseMaxLife * lifeMul);
                    cb.lifeDriven = true;
                } else if (cb.lifeDriven) {
                    write_f32(obj + bi.maxLifeOff, cb.baseMaxLife);
                    cb.lifeDriven = false;
                    cb.maxLifeCaptured = false;
                }
            }
        }
        if (bi.impactForceOff >= 0 && (impactActive || cb.impactDriven)) {
            if (!cb.impactCaptured) {
                float base = 0.f;
                if (read_val(obj + bi.impactForceOff, base, false) && std::isfinite(base)) {
                    cb.baseImpact = base;
                    cb.impactCaptured = true;
                }
            }
            if (cb.impactCaptured) {
                if (impactActive) {
                    write_f32(obj + bi.impactForceOff, cb.baseImpact * impactMul);
                    cb.impactDriven = true;
                } else if (cb.impactDriven) {
                    write_f32(obj + bi.impactForceOff, cb.baseImpact);
                    cb.impactDriven = false;
                    cb.impactCaptured = false;
                }
            }
        }
        const bool needSpeed = speedActive || cb.speedDriven;
        const bool needGravity = noDrop || gravActive || cb.gravityDriven;
        const bool doAim = hasTarget;
        if (!needSpeed && !needGravity && !doAim) continue;
        if (bi.movementOff < 0) continue;
        u64 mv = 0;
        if (!read_u64(obj + bi.movementOff, mv) || !mv) continue;
        const uintptr_t moveObj = uintptr_t(mv);
        if (!obj_valid_locked(moveObj)) continue;

        if (needGravity) {
            const i32 gravOff = projectile_gravity_offset_locked(moveObj);
            if (gravOff >= 0) {
                if (!cb.gravityCaptured) {
                    float g = 0.f;
                    if (read_val(moveObj + gravOff, g, false) && std::isfinite(g)) {
                        cb.baseGravity = g;
                        cb.gravityCaptured = true;
                    }
                }
                if (cb.gravityCaptured) {
                    if (noDrop) {
                        write_f32(moveObj + gravOff, 0.f);
                        cb.gravityDriven = true;
                    } else if (gravActive) {
                        write_f32(moveObj + gravOff, cb.baseGravity * gravMul);
                        cb.gravityDriven = true;
                    } else if (cb.gravityDriven) {
                        write_f32(moveObj + gravOff, cb.baseGravity);
                        cb.gravityDriven = false;
                        cb.gravityCaptured = false;
                    }
                }
            }
        }
        if (!needSpeed && !doAim) continue;
        const i32 velOff = projectile_velocity_offset_locked(moveObj);
        if (velOff < 0) continue;
        double vel[3] = {0, 0, 0};
        if (!read_mem(moveObj + velOff, vel, sizeof(vel))) continue;
        const double curSpeed = std::sqrt(vel[0] * vel[0] + vel[1] * vel[1] + vel[2] * vel[2]);
        if (!(curSpeed > 100.0) || !std::isfinite(curSpeed)) continue;
        double dir[3] = {vel[0] / curSpeed, vel[1] / curSpeed, vel[2] / curSpeed};

        if (doAim) {
            if (bi.rootOff < 0) continue;
            u64 root = 0;
            if (!read_u64(obj + bi.rootOff, root) || !root) continue;
            const uintptr_t rootObj = uintptr_t(root);
            if (!obj_valid_locked(rootObj)) continue;
            double bt[3] = {0, 0, 0}, bq[4] = {0, 0, 0, 1};
            if (!read_component_transform_locked(rootObj, bt, bq)) continue;
            double dx = targetPos[0] - bt[0], dy = targetPos[1] - bt[1], dz = targetPos[2] - bt[2];
            const double dl = std::sqrt(dx * dx + dy * dy + dz * dz);
            if (!(dl > 1.0) || !std::isfinite(dl)) continue;
            dx /= dl;
            dy /= dl;
            dz /= dl;
            if (strength < 0.999f) {
                double bx = dir[0] + (dx - dir[0]) * strength;
                double by = dir[1] + (dy - dir[1]) * strength;
                double bz = dir[2] + (dz - dir[2]) * strength;
                const double bn = std::sqrt(bx * bx + by * by + bz * bz);
                if (bn > 1e-4 && std::isfinite(bn)) {
                    dir[0] = bx / bn;
                    dir[1] = by / bn;
                    dir[2] = bz / bn;
                } else {
                    dir[0] = dx;
                    dir[1] = dy;
                    dir[2] = dz;
                }
            } else {
                dir[0] = dx;
                dir[1] = dy;
                dir[2] = dz;
            }
        }

        double outSpeed = curSpeed;
        if (speedActive) {
            if (!cb.speedCaptured && curSpeed > 100.0) {
                cb.baseSpeed = float(curSpeed);
                cb.speedCaptured = true;
            }
            if (cb.speedCaptured && cb.baseSpeed > 0.f) outSpeed = double(cb.baseSpeed) * double(speedMul);
            cb.speedDriven = true;
        } else if (cb.speedDriven) {
            if (cb.speedCaptured && cb.baseSpeed > 0.f) outSpeed = double(cb.baseSpeed);
            cb.speedDriven = false;
        }
        const double nv[3] = {dir[0] * outSpeed, dir[1] * outSpeed, dir[2] * outSpeed};
        if (write_mem_doubles(moveObj + velOff, nv) && doAim) ++aimed;
    }
    g_bulletAimed = aimed;
}

bool read_double_vec3_locked(uintptr_t addr, double out[3]) {
    if (!read_mem(addr, out, sizeof(double) * 3)) return false;
    double mag = 0.0;
    for (int i = 0; i < 3; ++i) {
        if (!std::isfinite(out[i]) || std::fabs(out[i]) > 1e6) return false;
        mag += std::fabs(out[i]);
    }
    return mag > 1e-6;
}

bool double_vec3_equals_locked(uintptr_t addr, const double v[3]) {
    double cur[3] = {0.0, 0.0, 0.0};
    if (!read_mem(addr, cur, sizeof(cur))) return false;
    for (int i = 0; i < 3; ++i) {
        if (std::fabs(cur[i] - v[i]) > 1e-5) return false;
    }
    return true;
}

// Player: Play Space Limit slider. Captures PlaySpaceLimits once per local
// pawn and scales all three components while the slider is above 1.0x.
void apply_playspace_locked() {
    const float mul = std::clamp(slider_value_locked("player_playspace", 1.f), 1.0f, 10.0f);
    const bool wantDrive = std::fabs(mul - 1.0f) > 0.001f;
    if (!g_localPawn || !obj_valid_locked(g_localPawn)) {
        restore_playspace_locked();
        return;
    }
    const uintptr_t pawnCls = obj_class_locked(g_localPawn);
    if (g_playSpace.pawn != g_localPawn || g_playSpace.pawnCls != pawnCls) {
        restore_playspace_locked();
        FieldInfo fi;
        if (find_property_locked(pawnCls, "PlaySpaceLimits", fi) &&
            fi.className == "StructProperty" && fi.offset >= 0) {
            double base[3] = {0.0, 0.0, 0.0};
            if (read_double_vec3_locked(g_localPawn + size_t(fi.offset), base)) {
                g_playSpace.pawn = g_localPawn;
                g_playSpace.pawnCls = pawnCls;
                g_playSpace.offset = fi.offset;
                for (int i = 0; i < 3; ++i) g_playSpace.base[i] = base[i];
                g_playSpace.captured = true;
            }
        }
    }
    if (!g_playSpace.captured) return;
    if (wantDrive) {
        double desired[3];
        for (int i = 0; i < 3; ++i) desired[i] = g_playSpace.base[i] * double(mul);
        if (!double_vec3_equals_locked(g_localPawn + size_t(g_playSpace.offset), desired))
            write_mem_doubles(g_localPawn + size_t(g_playSpace.offset), desired);
        g_playSpace.driven = true;
    } else if (g_playSpace.driven) {
        write_mem_doubles(g_localPawn + size_t(g_playSpace.offset), g_playSpace.base);
        g_playSpace.driven = false;
    }
}

// OP: Giant / Tiny Mode. Scales the local pawn's RootComponent RelativeScale3D
// and restores the captured baseline when returned to 1x or the pawn changes.
void apply_root_scale_locked() {
    const float mul = std::clamp(slider_value_locked("op_bodyscale", 1.f), 0.25f, 3.0f);
    const bool wantDrive = std::fabs(mul - 1.0f) > 0.001f;
    if (!g_rootComp || !obj_valid_locked(g_rootComp)) {
        restore_root_scale_locked();
        return;
    }
    const uintptr_t rootCls = obj_class_locked(g_rootComp);
    if (g_rootScale.comp != g_rootComp || g_rootScale.compCls != rootCls) {
        restore_root_scale_locked();
        FieldInfo fi;
        if (find_property_locked(rootCls, "RelativeScale3D", fi) &&
            fi.className == "StructProperty" && fi.offset >= 0) {
            double base[3] = {0.0, 0.0, 0.0};
            if (read_double_vec3_locked(g_rootComp + size_t(fi.offset), base)) {
                g_rootScale.comp = g_rootComp;
                g_rootScale.compCls = rootCls;
                g_rootScale.offset = fi.offset;
                for (int i = 0; i < 3; ++i) g_rootScale.base[i] = base[i];
                g_rootScale.captured = true;
            }
        }
    }
    if (!g_rootScale.captured) return;
    if (wantDrive) {
        double desired[3];
        for (int i = 0; i < 3; ++i) desired[i] = g_rootScale.base[i] * double(mul);
        if (!double_vec3_equals_locked(g_rootComp + size_t(g_rootScale.offset), desired))
            write_mem_doubles(g_rootComp + size_t(g_rootScale.offset), desired);
        g_rootScale.driven = true;
    } else if (g_rootScale.driven) {
        write_mem_doubles(g_rootComp + size_t(g_rootScale.offset), g_rootScale.base);
        g_rootScale.driven = false;
    }
}

// OP: per-target enemy modifiers. Uses the same throttled other-player scan as
// ESP/aim, captures each tracked pawn's Health / movement baselines once, and
// restores every captured field when the mod is turned off or the target drops
// out of scope.
void apply_enemy_mods_locked() {
    const bool oneHp = toggle_locked("op_onehp");
    const bool freeze = toggle_locked("op_freeze");
    const float enemyGrav = std::clamp(slider_value_locked("op_enemygrav", 1.f), 0.0f, 5.0f);
    const bool gravActive = std::fabs(enemyGrav - 1.f) > 0.001f;
    const float enemySize = std::clamp(slider_value_locked("op_enemysize", 1.f), 0.25f, 3.0f);
    const bool sizeActive = std::fabs(enemySize - 1.0f) > 0.001f;
    const float enemySpeed = std::clamp(slider_value_locked("op_enemyspeed", 1.f), 0.0f, 2.0f);
    const bool speedActive = std::fabs(enemySpeed - 1.0f) > 0.001f;
    const bool stripArmor = toggle_locked("op_enemyarmor");
    if (!oneHp && !freeze && !gravActive && !sizeActive && !speedActive && !stripArmor) {
        if (!g_enemyStates.empty()) restore_enemy_states_locked();
        return;
    }
    if (!g_objects.ok || !g_layout.valid) return;
    if (g_aimActors.empty() || g_ticks.load() >= g_nextAimScanTick) scan_aim_actors_locked();
    static unsigned stampCounter = 0;
    const unsigned stamp = ++stampCounter;
    for (const auto& a : g_aimActors) {
        if (!a.actor || a.actor == g_localPawn || !obj_valid_locked(a.actor)) continue;
        EnemyTargetState* s = nullptr;
        for (auto& st : g_enemyStates) {
            if (st.pawn == a.actor) {
                s = &st;
                break;
            }
        }
        if (!s) {
            EnemyTargetState fresh;
            fresh.pawn = a.actor;
            g_enemyStates.push_back(fresh);
            s = &g_enemyStates.back();
        }
        if (s->healthComp != a.healthComp || s->healthCls != a.healthCls) {
            if (s->hpDriven || s->hpCaptured) restore_enemy_health_locked(*s);
            s->healthComp = a.healthComp;
            s->healthCls = a.healthCls;
            s->healthOff = a.healthOff;
            s->deadOff = a.deadOff;
        }
        if (s->moveComp != a.moveComp || s->moveCls != a.moveCls) {
            if (s->walkDriven || s->walkCaptured) restore_enemy_walk_locked(*s);
            if (s->gravDriven || s->gravCaptured) restore_enemy_grav_locked(*s);
            s->moveComp = a.moveComp;
            s->moveCls = a.moveCls;
            s->walkOff = a.walkOff;
            s->crouchOff = a.crouchOff;
            s->gravOff = a.gravOff;
        }
        if (s->rootComp != a.root || s->rootCls != a.rootCls) {
            if (s->scaleDriven || s->scaleCaptured) restore_enemy_scale_locked(*s);
            s->rootComp = a.root;
            s->rootCls = a.rootCls;
            s->scaleOff = -1;
            FieldInfo fi;
            if (same_object_class_locked(a.root, a.rootCls) &&
                find_property_locked(obj_class_locked(a.root), "RelativeScale3D", fi) &&
                fi.className == "StructProperty" && fi.offset >= 0)
                s->scaleOff = fi.offset;
        }
        s->lastSeen = stamp;

        if (oneHp) {
            if (s->healthOff >= 0 && same_object_class_locked(s->healthComp, s->healthCls)) {
                bool dead = false;
                if (s->deadOff >= 0) {
                    u8 d = 0;
                    if (read_val<u8>(s->healthComp + size_t(s->deadOff), d, false) && d) dead = true;
                }
                float cur = 0.f;
                if (!dead && read_val(s->healthComp + size_t(s->healthOff), cur, false) && std::isfinite(cur) &&
                    cur > 0.f) {
                    if (!s->hpCaptured) {
                        s->baseHealth = cur;
                        s->hpCaptured = true;
                    }
                    if (std::fabs(cur - 1.f) > 0.0005f) write_f32(s->healthComp + size_t(s->healthOff), 1.f);
                    s->hpDriven = true;
                }
            }
        } else if (s->hpDriven || s->hpCaptured) {
            restore_enemy_health_locked(*s);
        }

        if (freeze || speedActive) {
            if ((s->walkOff >= 0 || s->crouchOff >= 0) && same_object_class_locked(s->moveComp, s->moveCls)) {
                if (!s->walkCaptured) {
                    float w = 0.f, cr = 0.f;
                    bool ok = true;
                    if (s->walkOff >= 0)
                        ok = ok && read_val(s->moveComp + size_t(s->walkOff), w, false) && std::isfinite(w);
                    if (s->crouchOff >= 0)
                        ok = ok && read_val(s->moveComp + size_t(s->crouchOff), cr, false) && std::isfinite(cr);
                    if (ok) {
                        s->baseWalk = w;
                        s->baseCrouch = cr;
                        s->walkCaptured = true;
                    }
                }
                if (s->walkCaptured) {
                    const float mul = freeze ? 0.f : enemySpeed;
                    if (s->walkOff >= 0) {
                        const float want = s->baseWalk * mul;
                        float cur = 0.f;
                        if (!read_val(s->moveComp + size_t(s->walkOff), cur, false) ||
                            std::fabs(cur - want) > 0.0005f)
                            write_f32(s->moveComp + size_t(s->walkOff), want);
                    }
                    if (s->crouchOff >= 0) {
                        const float want = s->baseCrouch * mul;
                        float cur = 0.f;
                        if (!read_val(s->moveComp + size_t(s->crouchOff), cur, false) ||
                            std::fabs(cur - want) > 0.0005f)
                            write_f32(s->moveComp + size_t(s->crouchOff), want);
                    }
                    s->walkDriven = true;
                }
            }
        } else if (s->walkDriven || s->walkCaptured) {
            restore_enemy_walk_locked(*s);
        }

        if (gravActive) {
            if (s->gravOff >= 0 && same_object_class_locked(s->moveComp, s->moveCls)) {
                float cur = 0.f;
                if (read_val(s->moveComp + size_t(s->gravOff), cur, false) && std::isfinite(cur)) {
                    if (!s->gravCaptured) {
                        s->baseGravity = cur;
                        s->gravCaptured = true;
                    }
                    if (s->gravCaptured) {
                        const float want = s->baseGravity * enemyGrav;
                        if (std::fabs(cur - want) > 0.0005f) write_f32(s->moveComp + size_t(s->gravOff), want);
                        s->gravDriven = true;
                    }
                }
            }
        } else if (s->gravDriven || s->gravCaptured) {
            restore_enemy_grav_locked(*s);
        }

        if (sizeActive) {
            if (s->scaleOff >= 0 && same_object_class_locked(s->rootComp, s->rootCls)) {
                if (!s->scaleCaptured) {
                    double base[3] = {1.0, 1.0, 1.0};
                    if (read_double_vec3_locked(s->rootComp + size_t(s->scaleOff), base)) {
                        for (int i = 0; i < 3; ++i) s->baseScale[i] = base[i];
                        s->scaleCaptured = true;
                    }
                }
                if (s->scaleCaptured) {
                    double desired[3];
                    for (int i = 0; i < 3; ++i) desired[i] = s->baseScale[i] * double(enemySize);
                    if (!double_vec3_equals_locked(s->rootComp + size_t(s->scaleOff), desired))
                        write_mem_doubles(s->rootComp + size_t(s->scaleOff), desired);
                    s->scaleDriven = true;
                }
            }
        } else if (s->scaleDriven || s->scaleCaptured) {
            restore_enemy_scale_locked(*s);
        }

        if (!s->armorResolved && obj_valid_locked(s->pawn)) {
            FieldInfo af, hf;
            const uintptr_t pcls = obj_class_locked(s->pawn);
            if (find_property_locked(pcls, "Armour", af) && af.className == "IntProperty" && af.offset >= 0)
                s->armorOff = af.offset;
            if (find_property_locked(pcls, "HelmetArmour", hf) && hf.className == "IntProperty" && hf.offset >= 0)
                s->helmetOff = hf.offset;
            s->armorResolved = true;
        }
        if (stripArmor) {
            if (s->armorOff >= 0 || s->helmetOff >= 0) {
                if (!s->armorCaptured && obj_valid_locked(s->pawn)) {
                    i32 a = 0, h = 0;
                    bool ok = true;
                    if (s->armorOff >= 0)
                        ok = ok && read_i32(s->pawn + size_t(s->armorOff), a);
                    if (s->helmetOff >= 0)
                        ok = ok && read_i32(s->pawn + size_t(s->helmetOff), h);
                    if (ok) {
                        s->baseArmor = a;
                        s->baseHelmet = h;
                        s->armorCaptured = true;
                    }
                }
                if (s->armorCaptured && obj_valid_locked(s->pawn)) {
                    if (s->armorOff >= 0) write_i32(s->pawn + size_t(s->armorOff), 0);
                    if (s->helmetOff >= 0) write_i32(s->pawn + size_t(s->helmetOff), 0);
                    s->armorDriven = true;
                }
            }
        } else if (s->armorDriven || s->armorCaptured) {
            restore_enemy_armor_locked(*s);
        }
    }
    for (size_t i = 0; i < g_enemyStates.size();) {
        if (g_enemyStates[i].lastSeen != stamp) {
            restore_enemy_state_locked(g_enemyStates[i]);
            g_enemyStates.erase(g_enemyStates.begin() + std::ptrdiff_t(i));
        } else {
            ++i;
        }
    }
}

void apply_mods_locked() {

    g_dirty = false;
    if (!g_localPc || !g_localPawn || !verify_local_locked()) return;

    // Track the currently held item/gun so bullet ownership checks know which
    // objects belong to the local player. Prefer the right hand, then left;
    // keep the last valid gun cached while pickup pointers briefly flicker
    // (find_held_gun_locked() owns the stale timeout).
    {
        const uintptr_t itR = item_from_controller_locked(g_rightCtrl);
        const uintptr_t itL = item_from_controller_locked(g_leftCtrl);
        g_heldItem = itR ? itR : itL;
        uintptr_t g = gun_from_controller_locked(g_rightCtrl);
        if (!g) g = gun_from_controller_locked(g_leftCtrl);
        if (g) g_heldGun = g;
        else if (g_heldGun && (!obj_valid_locked(g_heldGun) ||
                               !gun_class_is_gun_locked(obj_class_locked(g_heldGun))))
            g_heldGun = 0;
    }
    // Name Spoofer / Hider rewrites the local player state name in place and
    // restores it on disable/respawn.
    apply_name_spoof_locked();
    const bool noFallDamage = toggle_locked("movement_nofalldamage");

    // Wall-clock delta for per-second regeneration sliders. tick runs once per
    // OpenXR frame (~72-120 Hz); ignore gaps large enough to be a menu idle
    // spell so enabling a regen slider never produces a one-frame spike.
    float frameDt = 0.f;
    {
        static auto lastWall = std::chrono::steady_clock::now();
        const auto now = std::chrono::steady_clock::now();
        const float dt = std::chrono::duration<float>(now - lastWall).count();
        lastWall = now;
        frameDt = (dt > 0.f && dt < 0.25f) ? dt : 0.f;
    }

    const bool god = toggle_locked("player_godmode") || toggle_locked("op_rage");
    const float maxHealthMul = std::clamp(slider_value_locked("player_maxhealth", 1.f), 0.5f, 5.f);
    const bool maxHealthActive = std::fabs(maxHealthMul - 1.f) > 0.001f;
    const float healthRegen = std::clamp(slider_value_locked("player_healthregen", 0.f), 0.f, 100.f);
    const float dmgTaken = std::clamp(slider_value_locked("player_damagetaken", 1.f), 0.f, 2.f);
    const bool dmgTakenActive = std::fabs(dmgTaken - 1.f) > 0.001f;
    if (g_healthComp && obj_valid_locked(g_healthComp)) {
        float maxHealth = g_bMaxHealth.resolved ? g_bMaxHealth.baseline : 100.f;
        if (g_bMaxHealth.resolved) {
            write_bound_held_locked(g_healthComp, g_bMaxHealth, maxHealthActive,
                                    g_bMaxHealth.baseline * maxHealthMul);
            float mh = 0.f;
            if (get_float_field_locked(g_healthComp, g_bMaxHealth.field, mh) && mh > 0.f) maxHealth = mh;
        }
        if (maxHealth <= 0.f) maxHealth = 100.f;
        if (god) {
            write_bound_held_locked(g_healthComp, g_bHealth, true, maxHealth);
            if (g_bHealthDead.resolved) write_bool_held_locked(g_healthComp, g_bHealthDead, true, false);
        } else {
            // God Mode's Health hold is released first (restoring the captured
            // baseline only if the game has not changed Health since our write).
            if (g_bHealth.wasDriven) write_bound_held_locked(g_healthComp, g_bHealth, false, 0.f);
            // Health Regeneration nudges current Health toward MaxHealth at the
            // configured HP/s while alive. It writes directly and never rolls
            // Health back when the slider is disabled or reaches full health.
            if (healthRegen > 0.01f && g_bHealth.resolved && frameDt > 0.f) {
                float cur = 0.f;
                bool dead = false;
                if (g_bHealthDead.resolved) {
                    u8 dv = 0;
                    if (read_val<u8>(g_healthComp + g_bHealthDead.field.offset, dv, false)) dead = dv != 0;
                }
                if (!dead && get_float_field_locked(g_healthComp, g_bHealth.field, cur) && cur > 0.f &&
                    cur < maxHealth) {
                    const float want = std::min(maxHealth, cur + healthRegen * frameDt);
                    if (std::isfinite(want))
                        set_float_field_locked(g_healthComp, g_bHealth.field, want);
                }
            }
            if (g_bHealthDead.resolved) write_bool_held_locked(g_healthComp, g_bHealthDead, false, false);
        }
        if (g_bDamageMul.resolved) {
            if (god) write_bound_held_locked(g_healthComp, g_bDamageMul, true, 0.f);
            else if (dmgTakenActive)
                write_bound_held_locked(g_healthComp, g_bDamageMul, true, g_bDamageMul.baseline * dmgTaken);
            else if (g_bDamageMul.wasDriven)
                write_bound_held_locked(g_healthComp, g_bDamageMul, false, 0.f);
        }
    }
    if (g_bInvul.resolved) write_bool_held_locked(g_localPawn, g_bInvul, god, true);

    const bool armor = toggle_locked("player_infinitearmor") || toggle_locked("op_rage");
    const float armorRegen = std::clamp(slider_value_locked("player_armorregenspd", 0.f), 0.f, 100.f);
    auto applyArmorRegen = [&](BoundInt& b, float& acc) {
        if (!b.resolved) return;
        if (armor) {
            write_int_held_locked(g_localPawn, b, true, std::max<i32>(b.baseline, 100));
            acc = 0.f;
            return;
        }
        // Release Infinite Armor's held value first, then regenerate with a
        // direct write so disabling the slider never rolls Armour back down.
        if (b.wasDriven) {
            write_int_held_locked(g_localPawn, b, false, 0);
            acc = 0.f;
        }
        if (armorRegen <= 0.01f || g_localPawn == 0 || !obj_valid_locked(g_localPawn)) return;
        i32 cur = 0;
        if (!read_i32(g_localPawn + size_t(b.field.offset), cur) || cur < 0 || cur >= 100) return;
        acc += armorRegen * frameDt;
        const i32 step = i32(acc);
        if (step > 0) {
            acc -= float(step);
            write_i32(g_localPawn + size_t(b.field.offset), std::min<i32>(100, cur + step));
        }
    };
    applyArmorRegen(g_bArmour, g_armorRegenAcc);
    applyArmorRegen(g_bHelmet, g_helmetRegenAcc);

    // Ignore slow effects: neutralise the local pawn's slow multiplier and
    // durations, restoring captured baselines when released.
    const bool noSlow = toggle_locked("player_noslow");
    if (g_bSlowMul.resolved) write_bound_held_locked(g_localPawn, g_bSlowMul, noSlow, 1.0f);
    if (g_bMaxSlow.resolved) write_bound_held_locked(g_localPawn, g_bMaxSlow, noSlow, 0.0f);
    if (g_bHitSlow.resolved) write_bound_held_locked(g_localPawn, g_bHitSlow, noSlow, 0.0f);

    // No Camera Clip: disable PavlovPawn camera-clip protection and clear the
    // VRPawn camera-clip flag, restoring both captured bool baselines.
    const bool camClip = toggle_locked("player_cameraclip");
    if (g_bCamClipProtect.resolved)
        write_bool_held_locked(g_localPawn, g_bCamClipProtect, camClip, false);
    if (g_bVRPawnCamClip.resolved)
        write_bool_held_locked(g_localPawn, g_bVRPawnCamClip, camClip, false);

    // Out-of-Bounds Bypass: clear the OOB and play-space-exploit flags and hold
    // the exploit kill delay at one hour while active.
    const bool oobBypass = toggle_locked("player_oob");
    if (g_bOOBEnabled.resolved) write_bool_held_locked(g_localPawn, g_bOOBEnabled, oobBypass, false);
    if (g_bUnderPlaySpaceExploit.resolved)
        write_bool_held_locked(g_localPawn, g_bUnderPlaySpaceExploit, oobBypass, false);
    if (g_bPlaySpaceKillDelay.resolved)
        write_bound_held_locked(g_localPawn, g_bPlaySpaceKillDelay, oobBypass, 3600.f);

    // v0.2.6 local pawn modifiers: motion vignette suppression, spawn
    // protection duration override and silent footsteps with baseline restore.
    const bool vignetteOff = toggle_locked("player_vignette");
    const float vignetteScale = std::clamp(slider_value_locked("player_vignettescale", 1.f), 0.f, 1.5f);
    const bool vignetteScaled = std::fabs(vignetteScale - 1.f) > 0.001f;
    if (g_vignetteComp && obj_valid_locked(g_vignetteComp)) {
        auto driveVignette = [&](BoundFloat& b) {
            if (!b.resolved) return;
            if (vignetteOff) write_bound_held_locked(g_vignetteComp, b, true, 0.f);
            else if (vignetteScaled)
                write_bound_held_locked(g_vignetteComp, b, true, b.baseline * vignetteScale);
            else write_bound_held_locked(g_vignetteComp, b, false, 0.f);
        };
        driveVignette(g_bVignetteMul);
        driveVignette(g_bVignetteIntensity);
        driveVignette(g_bVignetteTarget);
    }
    const float spawnProtRaw = std::clamp(slider_value_locked("player_spawnprotect", 5.f), 0.f, 60.f);
    if (g_bSpawnProt.resolved)
        write_bound_held_locked(g_localPawn, g_bSpawnProt, std::fabs(spawnProtRaw - 5.f) > 0.001f,
                                spawnProtRaw);
    const bool silentSteps = toggle_locked("player_silentsteps");
    const float stepRate = std::clamp(slider_value_locked("player_footsteprate", 1.f), 0.25f, 4.f);
    const bool stepRateActive = std::fabs(stepRate - 1.f) > 0.001f;
    if (g_bFootstepInterval.resolved) {
        if (silentSteps)
            write_bound_held_locked(g_localPawn, g_bFootstepInterval, true,
                                    std::max(g_bFootstepInterval.baseline, 30.f));
        else if (stepRateActive)
            write_bound_held_locked(g_localPawn, g_bFootstepInterval, true,
                                    g_bFootstepInterval.baseline * stepRate);
        else write_bound_held_locked(g_localPawn, g_bFootstepInterval, false, 0.f);
    }
    if (g_bMinFootstepInterval.resolved) {
        if (silentSteps)
            write_bound_held_locked(g_localPawn, g_bMinFootstepInterval, true,
                                    std::max(g_bMinFootstepInterval.baseline, 30.f));
        else if (stepRateActive)
            write_bound_held_locked(g_localPawn, g_bMinFootstepInterval, true,
                                    g_bMinFootstepInterval.baseline * stepRate);
        else write_bound_held_locked(g_localPawn, g_bMinFootstepInterval, false, 0.f);
    }
    const float heightMul = std::clamp(slider_value_locked("player_heightoffset", 1.f), 0.7f, 1.3f);
    if (g_bHeightOffset.resolved)
        write_bound_held_locked(g_localPawn, g_bHeightOffset, std::fabs(heightMul - 1.f) > 0.001f,
                                g_bHeightOffset.baseline * heightMul);
    const float fadeMul = std::clamp(slider_value_locked("player_teleportfade", 1.f), 0.f, 2.f);
    if (g_bTeleportFade.resolved)
        write_bound_held_locked(g_localPawn, g_bTeleportFade, std::fabs(fadeMul - 1.f) > 0.001f,
                                g_bTeleportFade.baseline * fadeMul);

    if (g_localPs && obj_valid_locked(g_localPs)) {
        const bool cash = toggle_locked("player_infinitecash");
        if (g_bCash.resolved) write_int_held_locked(g_localPs, g_bCash, cash, 99999);
        const bool instantRespawn = toggle_locked("player_instantrespawn");
        if (g_bRespawn.resolved) write_int_held_locked(g_localPs, g_bRespawn, instantRespawn, 0);
        const bool virtualStock = toggle_locked("player_virtualstock");
        if (g_bVirtualStock.resolved)
            write_bool_held_locked(g_localPs, g_bVirtualStock, virtualStock, true);
        if (g_bRespawnExtra.resolved)
            write_bound_held_locked(g_localPs, g_bRespawnExtra, instantRespawn, 0.f);
        const bool leftHanded = toggle_locked("player_lefthanded");
        if (g_bRightHanded.resolved)
            write_bool_held_locked(g_localPs, g_bRightHanded, leftHanded, false);
    }
    if (g_bGameNoFall.resolved && g_gameState && obj_valid_locked(g_gameState))
        write_bool_held_locked(g_gameState, g_bGameNoFall, noFallDamage, true);

    // v0.2.5 local/OP helpers: play-space scale, body scale and per-target
    // enemy modifiers. Run before the movement-component early return so they
    // keep ticking and restoring even if the movement component is absent.
    apply_playspace_locked();
    apply_root_scale_locked();
    apply_enemy_mods_locked();

    // Held-weapon modifiers and ammunition live in the same scan. The full
    // GObjects fallback scan is throttled; the normal path follows the
    // controller's Pickup pointer first with Grabbed/cached fallbacks.
    const bool gunModsActive = gun_mods_active_locked();
    if (gunModsActive || g_gunBase.valid) {
        const uintptr_t gun = find_held_gun_locked((g_ticks.load() % 30u) == 0u);
        if (gun) g_heldGun = gun;
        apply_gun_mods_locked(gun);
        if (gun && ammo_refill_active_locked()) apply_ammo_locked(gun);
        // All driven gun fields have been restored; drop the baseline so a
        // later tick with no gun mods skips this whole reflection path.
        if (!gunModsActive && g_gunBase.valid) g_gunBase = GunBaseline{};
    }

    apply_bullet_mods_locked();

    if (!g_moveComp || !obj_valid_locked(g_moveComp)) {
        if (g_fly.active) stop_fly_locked();
        return;
    }
    const float speedMul = std::clamp(slider_mul_locked("movement_speed", 1.0f), 0.25f, 25.0f);
    const float sprintMul = slider_mul_locked("movement_sprint", 1.0f);
    const float crouchMul = slider_mul_locked("movement_crouch", 1.0f);
    const float sprintAccelMul = std::clamp(slider_mul_locked("movement_sprintaccel", 1.0f), 0.1f, 5.0f);
    const float adsMul = std::clamp(slider_mul_locked("movement_adsspeed", 1.0f), 0.1f, 5.0f);
    const float gravMul = gravity_mul_locked();
    const bool fly = toggle_locked("movement_fly");
    const bool airControl = toggle_locked("movement_aircontrol");
    const int frictionMode = friction_mode_locked();
    const bool stepHeight = toggle_locked("movement_stepheight");
    const bool instantStop = toggle_locked("movement_instantstop");
    const bool gravDriven = std::fabs(gravMul - 1.0f) > 0.001f;
    const bool frictionDriven = frictionMode != 0;

    if (g_bWalk.resolved)
        write_bound_held_locked(g_moveComp, g_bWalk, std::fabs(speedMul - 1.0f) > 0.001f,
                                g_bWalk.baseline * speedMul);
    if (g_bSprintMul.resolved)
        write_bound_held_locked(g_moveComp, g_bSprintMul, sprintMul != 1.0f, g_bSprintMul.baseline * sprintMul);
    if (g_bSprintAccel.resolved)
        write_bound_held_locked(g_moveComp, g_bSprintAccel, std::fabs(sprintAccelMul - 1.0f) > 0.001f,
                                g_bSprintAccel.baseline * sprintAccelMul);
    if (g_bADSSpeed.resolved)
        write_bound_held_locked(g_moveComp, g_bADSSpeed, std::fabs(adsMul - 1.0f) > 0.001f,
                                g_bADSSpeed.baseline * adsMul);
    {
        const float crouchHeightMul = std::clamp(slider_mul_locked("movement_crouchheight", 1.f), 0.5f, 2.f);
        if (g_bCrouchedHalfHeight.resolved)
            write_bound_held_locked(g_moveComp, g_bCrouchedHalfHeight,
                                    std::fabs(crouchHeightMul - 1.f) > 0.001f,
                                    g_bCrouchedHalfHeight.baseline * crouchHeightMul);
        const float airControlBoostMul = std::clamp(slider_mul_locked("movement_aircontrolboost", 1.f), 1.f, 5.f);
        if (g_bAirControlBoost.resolved)
            write_bound_held_locked(g_moveComp, g_bAirControlBoost,
                                    std::fabs(airControlBoostMul - 1.f) > 0.001f,
                                    g_bAirControlBoost.baseline * airControlBoostMul);
    }
    if (g_bCrouch.resolved)
        write_bound_held_locked(g_moveComp, g_bCrouch, crouchMul != 1.0f, g_bCrouch.baseline * crouchMul);
    {
        const float jumpMul = std::clamp(slider_value_locked("movement_jumpheight", 1.f), 0.25f, 3.f);
        if (g_bJumpZ.resolved)
            write_bound_held_locked(g_moveComp, g_bJumpZ, std::fabs(jumpMul - 1.f) > 0.001f,
                                    g_bJumpZ.baseline * jumpMul);
        if (g_bJumpMax.resolved && g_localPawn) {
            static constexpr i32 kJumps[4] = {1, 2, 3, 5};
            const ModState* jm = state_locked("movement_multijump");
            const int jmCycle = jm ? std::clamp(jm->cycle, 0, 3) : 0;
            const i32 want = jmCycle == 0 ? g_bJumpMax.baseline
                                          : std::max<i32>(g_bJumpMax.baseline, kJumps[jmCycle]);
            write_int_held_locked(g_localPawn, g_bJumpMax, jmCycle != 0, want);
        }
    }
    if (g_bGravity.resolved)
        write_bound_held_locked(g_moveComp, g_bGravity, gravDriven, g_bGravity.baseline * gravMul);
    if (g_bAirControl.resolved) write_bound_held_locked(g_moveComp, g_bAirControl, airControl, 1.0f);
    if (g_bGroundFriction.resolved)
        write_bound_held_locked(g_moveComp, g_bGroundFriction, frictionDriven,
                                frictionMode == 1 ? 0.05f : 0.0f);
    if (g_bBraking.resolved) write_bound_held_locked(g_moveComp, g_bBraking, frictionMode == 2, 0.0f);
    if (g_bStepHeight.resolved)
        write_bound_held_locked(g_moveComp, g_bStepHeight, stepHeight, std::max(g_bStepHeight.baseline, 100.f));
    if (g_bInstantStop.resolved) write_bound_held_locked(g_moveComp, g_bInstantStop, instantStop, 10000.f);
    if (g_bAccel.resolved) {
        const float accelMul = std::clamp(slider_mul_locked("movement_accel", 1.0f), 0.1f, 10.0f);
        write_bound_held_locked(g_moveComp, g_bAccel, std::fabs(accelMul - 1.0f) > 0.001f,
                                g_bAccel.baseline * accelMul);
    }
    if (g_bApplyFallDamage.resolved)
        write_bool_held_locked(g_moveComp, g_bApplyFallDamage, noFallDamage, false);
    if (g_bFallDamage.resolved) {
        const float fallDmgMul = std::clamp(slider_value_locked("player_falldamagescale", 1.f), 0.f, 3.f);
        if (noFallDamage) write_bound_held_locked(g_moveComp, g_bFallDamage, true, 0.f);
        else if (std::fabs(fallDmgMul - 1.f) > 0.001f)
            write_bound_held_locked(g_moveComp, g_bFallDamage, true, g_bFallDamage.baseline * fallDmgMul);
        else write_bound_held_locked(g_moveComp, g_bFallDamage, false, 0.f);
    }
    // Steep slopes: raise WalkableFloorAngle to at least 80 degrees and lower
    // WalkableFloorZ to cos(angle) so UE accepts steep surfaces as walkable.
    const bool steepSlopes = toggle_locked("movement_steepslopes");
    if (g_bWalkableAngle.resolved) {
        const float angle = std::clamp(std::max(g_bWalkableAngle.baseline, 80.0f), 1.0f, 89.0f);
        write_bound_held_locked(g_moveComp, g_bWalkableAngle, steepSlopes, angle);
    }
    if (g_bWalkableZ.resolved) {
        const float baseAngle = g_bWalkableAngle.resolved ? g_bWalkableAngle.baseline : 45.0f;
        const float angle = std::clamp(std::max(baseAngle, 80.0f), 1.0f, 89.0f);
        const float z = std::cos(angle * 3.14159265358979323846f / 180.0f);
        write_bound_held_locked(g_moveComp, g_bWalkableZ, steepSlopes, z);
    }
    // Air momentum: remove falling lateral friction and falling braking so
    // horizontal velocity is preserved while airborne.
    const bool airMomentum = toggle_locked("movement_airmomentum");
    if (g_bFallingFriction.resolved)
        write_bound_held_locked(g_moveComp, g_bFallingFriction, airMomentum, 0.0f);
    if (g_bBrakingFalling.resolved)
        write_bound_held_locked(g_moveComp, g_bBrakingFalling, airMomentum, 0.0f);
    // Fly Mode: MOVE_Flying with full 3D HMD-relative velocity from the
    // overlay-owned thumbsticks; restores previous mode/velocity settings when
    // disabled or the local pawn changes.
    update_fly_locked(fly);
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
    g_propCache.clear();
    g_actorClassFilter.clear();
    g_ufuncCache.clear();
    g_actionClassCache.clear();
    g_gameMode = 0;
    g_staticsCdo = 0;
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
        if (g_healthComp && g_bMaxHealth.resolved)
            read_val(g_healthComp + g_bMaxHealth.field.offset, mh, false);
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
    add("v0.2.5 bindings clip=%s/%s oob=%s/%s killdelay=%s vstock=%s playSpace=%s scale=%s enemies=%zu\n",
        g_bCamClipProtect.resolved ? "yes" : "no", g_bVRPawnCamClip.resolved ? "yes" : "no",
        g_bOOBEnabled.resolved ? "yes" : "no", g_bUnderPlaySpaceExploit.resolved ? "yes" : "no",
        g_bPlaySpaceKillDelay.resolved ? "yes" : "no", g_bVirtualStock.resolved ? "yes" : "no",
        g_playSpace.captured ? "yes" : "no", g_rootScale.captured ? "yes" : "no", g_enemyStates.size());
    add("v0.2.6 bindings vignette=%s/%s/%s spawnprot=%s steps=%s/%s crouchH=%s airBoost=%s gun=%s\n",
        g_bVignetteMul.resolved ? "yes" : "no", g_bVignetteIntensity.resolved ? "yes" : "no",
        g_bVignetteTarget.resolved ? "yes" : "no", g_bSpawnProt.resolved ? "yes" : "no",
        g_bFootstepInterval.resolved ? "yes" : "no", g_bMinFootstepInterval.resolved ? "yes" : "no",
        g_bCrouchedHalfHeight.resolved ? "yes" : "no", g_bAirControlBoost.resolved ? "yes" : "no",
        g_gunBase.valid ? "yes" : "no");
    return std::string(buf, size_t(off));
}

void rebuild_report_locked() { g_report = build_report_locked(); }

}  // namespace

// Game-thread pump: invoked from frida/pavlov_spawn.js through the
// ProcessEvent wrapper hook. Uses a non-blocking lock and a thread_local
// recursion guard because ProcessEvent calls made from here re-enter the hook.
void game_pump() {
    if (g_pendingSpawnCount.load() == 0) return;
    static thread_local bool inPump = false;
    if (inPump) return;
    inPump = true;
    g_pumpCalls.fetch_add(1);
    {
        std::unique_lock<std::mutex> lock(g_mutex, std::try_to_lock);
        if (lock.owns_lock()) {
            g_lastPumpTick = g_ticks.load();
            drain_pending_spawns_locked();
        }
    }
    inPump = false;
}

void set_controller_input(float lx, float ly, float rx, float ry, bool menuOpen) {
    auto clean = [](float v) {
        return (std::isfinite(v) && std::fabs(v) <= 1.5f) ? std::clamp(v, -1.f, 1.f) : 0.f;
    };
    std::lock_guard<std::mutex> lock(g_mutex);
    g_pad.lx = clean(lx);
    g_pad.ly = clean(ly);
    g_pad.rx = clean(rx);
    g_pad.ry = clean(ry);
    g_pad.menuOpen = menuOpen;
}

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
        // A queued spawn cannot run before a local pawn exists; expire stale
        // requests instead of executing them on a later unrelated respawn.
        if (!g_pendingSpawns.empty() && g_ticks.load() - g_pendingSpawns.front().queuedTick > 300u)
            clear_pending_spawns_locked();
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
    // Never execute queued spawner/OP actions on the overlay tick thread: they
    // must run on the game thread via the ProcessEvent pump hook. If the pump
    // is unavailable, report each skipped request once and expire it instead of
    // calling UFunctions concurrently with the game thread.
    if (!g_pendingSpawns.empty()) {
        const unsigned age = g_ticks.load() - g_pendingSpawns.front().queuedTick;
        if (age >= 12u) {
            if (!g_pumpSkipLogged) {
                g_pumpSkipLogged = true;
                PV_SDK_LOG("pump: %zu queued action(s) waiting but game-thread pump hook is not ready; skipping "
                           "(no off-thread UFunction calls)",
                           g_pendingSpawns.size());
            }
            if (age >= 300u) {
                clear_pending_spawns_locked();
                g_pumpSkipLogged = false;
            }
        }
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
        // Sliders emit a change on every drag frame; log those at most twice a
        // second (or on the first change) so logcat stays responsive.
        bool shouldLog = true;
        if (type == 3) {
            ModState& st = g_modStates.find(modId)->second;
            const unsigned tick = g_ticks.load();
            if (st.lastLogTick != 0 && tick - st.lastLogTick < 45u) {
                shouldLog = false;
            } else {
                st.lastLogTick = tick ? tick : 1u;
            }
        }
        if (shouldLog) {
            PV_SDK_LOG("mod %s/%s -> type=%d on=%d cycle=%d value=%.3f", categoryId ? categoryId : "?", modId,
                       type, on ? 1 : 0, cycleIndex, value);
        }
    }
}

void on_mod_action(const char* categoryId, const char* modId) {
    if (!modId) return;
    std::lock_guard<std::mutex> lock(g_mutex);
    PV_SDK_LOG("action %s/%s", categoryId ? categoryId : "?", modId);
    if (std::strcmp(modId, "engine_exec_test") == 0) {
        // Run a fresh reflection scan even after startup init; the old guard
        // made this a no-op once tick() had initialised the SDK.
        if (!g_inited) ensure_init_locked();
        discover_all_locked();
        rebuild_report_locked();
        g_dirty = true;
    }
    if (std::strcmp(modId, "weapons_gungive") == 0) {
        if (!g_inited) ensure_init_locked();
        const ModState* s = state_locked("weapons_gunspawn");
        const int idx = s ? std::clamp(s->cycle, 0, kGunSpawnOptionCount - 1) : 0;
        queue_pending_spawn_locked(kPendingGun, idx);
    }
    if (std::strcmp(modId, "weapons_vehiclespawn") == 0) {
        if (!g_inited) ensure_init_locked();
        const ModState* s = state_locked("weapons_vehicle");
        const int idx = s ? std::clamp(s->cycle, 0, kVehicleSpawnOptionCount - 1) : 0;
        queue_pending_spawn_locked(kPendingVehicle, idx);
    }
    if (std::strcmp(modId, "op_killall") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingKillAll, 0);
    }
    if (std::strcmp(modId, "weapons_refillnow") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingRefillAmmo, 0);
    }
    if (std::strcmp(modId, "weapons_givekit") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingGun, 0);   // "ak"
        queue_pending_spawn_locked(kPendingGun, 13);  // "m9"
    }
    if (std::strcmp(modId, "op_killnearest") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingKillNearest, 0);
    }
    if (std::strcmp(modId, "engine_probecoverage") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingCoverage, 0);
    }
    if (std::strcmp(modId, "engine_dumpplayers") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingDumpPlayers, 0);
    }
    if (std::strcmp(modId, "engine_rebind") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingRebind, 0);
    }
    if (std::strcmp(modId, "weapons_instantplant") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingInstantPlant, 0);
    }
    if (std::strcmp(modId, "weapons_plantanywhere") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingPlantAnywhere, 0);
    }
    if (std::strcmp(modId, "weapons_defuse") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingDefuse, 0);
    }
    if (std::strcmp(modId, "weapons_detonate") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingDetonate, 0);
    }
    if (std::strcmp(modId, "weapons_givebomb") == 0) {
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingGiveBomb, 0);
    }
    if (std::strcmp(modId, "engine_dumpheld") == 0) {
        // Queue onto the ProcessEvent pump: the full GObjects scan and
        // reflection dump took the render-thread mutex and caused a one-click
        // hitch when run inline from the menu callback.
        if (!g_inited) ensure_init_locked();
        queue_pending_spawn_locked(kPendingDumpHeld, 0);
    }
    g_dirty = true;
}

void ui_log(const char* msg) {
    if (msg && *msg) PV_SDK_LOG("%s", msg);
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
    g_bulletSweepCursor = 0;
    g_nextBulletScanTick = 0;
    clear_pending_spawns_locked();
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
        const bool combatWatch = toggle_locked("combat_aimbot") ||
                                 toggle_locked("combat_oneshot") ||
                                 std::fabs(slider_mul_locked("combat_damage", 1.0f) - 1.0f) > 0.001f ||
                                 toggle_locked("combat_penetration") ||
                                 std::fabs(slider_mul_locked("combat_penmul", 1.0f) - 1.0f) > 0.001f ||
                                 toggle_locked("op_rage");
        if (combatWatch) {
            const char* sh = !g_bulletLocalShooterCls.empty() ? g_bulletLocalShooterCls.c_str()
                                                               : g_bulletShooterCls.c_str();
            std::snprintf(text, sizeof(text),
                          "UE: %d objs, %d name blocks | mapped=%d/%d | tracked=%zu active=%d | bul=%d/%d aim=%d "
                          "fire=%d/%d/%d fh=%d%s%s",
                          g_objects.numElements, g_names.usedBlocks, mapped_movement_count_locked(),
                          kMovementModTotal, g_modStates.size(), active_mod_count_locked(), g_bulletOwned,
                          g_bulletSeen, g_bulletAimed, g_fireApplied, g_fireLocal, g_fireCalls,
                          g_fireHookReady ? 1 : 0, sh[0] ? " sh=" : "", sh);
        } else {
            std::snprintf(text, sizeof(text),
                          "UE: %d objs, %d name blocks | mapped=%d/%d | tracked=%zu active=%d | esp=%zu eng=%zu",
                          g_objects.numElements, g_names.usedBlocks, mapped_movement_count_locked(),
                          kMovementModTotal, g_modStates.size(), active_mod_count_locked(), g_espTargets.size(),
                          g_enemyStates.size());
        }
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

bool aim_fov_ring_active() {
    std::lock_guard<std::mutex> lock(g_mutex);
    return toggle_locked("combat_aimfovcircle");
}

EspStyle esp_style() {
    std::lock_guard<std::mutex> lock(g_mutex);
    EspStyle s;
    s.enabled = toggle_locked("visuals_esp");
    s.names = toggle_locked("visuals_espnames");
    s.distance = toggle_locked("visuals_espdistance");
    s.health = toggle_locked("visuals_esphealth");
    s.teamColors = toggle_locked("visuals_espteam");
    s.boxes = toggle_locked("visuals_espboxes");
    s.lines = toggle_locked("visuals_esplines");
    s.skeleton = toggle_locked("visuals_espskeleton");
    if (const ModState* m = state_locked("visuals_espboxstyle")) s.boxStyle = std::clamp(m->cycle, 0, 2);
    s.tracers = toggle_locked("visuals_esptracer");
    s.headRing = toggle_locked("visuals_espheadring");
    if (const ModState* m = state_locked("visuals_espdistunit")) s.distanceUnit = std::clamp(m->cycle, 0, 1);
    s.healthNumbers = toggle_locked("visuals_esphealthnum");
    if (const ModState* m = state_locked("visuals_espcolor")) s.enemyColor = std::clamp(m->cycle, 0, 4);
    s.alpha = std::clamp(slider_value_locked("visuals_espalpha", 0.9f), 0.25f, 1.0f);
    s.textScale = std::clamp(slider_value_locked("visuals_esptextscale", 1.0f), 0.75f, 1.5f);
    s.boxFill = toggle_locked("visuals_espboxfill");
    s.aimFovCircle = toggle_locked("combat_aimfovcircle");
    s.aimFovDeg = std::clamp(slider_value_locked("combat_aimbotfov", 25.f), 1.f, 180.f);
    return s;
}

bool esp_camera(double t[3], double q[4]) {
    std::lock_guard<std::mutex> lock(g_mutex);
    if (!g_camValid || !t || !q) return false;
    for (int i = 0; i < 3; ++i) t[i] = g_camT[i];
    for (int i = 0; i < 4; ++i) q[i] = g_camQ[i];
    return true;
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

// Called from the Frida hook on the authoritative bullet-spawn function. Returns
// true when the outgoing aim vector was redirected to the current aim target.
bool fire_aim_override(uintptr_t pc, uintptr_t params) {
    // Called from the game's firing thread via the Frida hook. Never block that
    // thread behind a render-tick lock: if the overlay is mid-update, skip this
    // shot's redirect instead of introducing frame/game-thread stalls.
    std::unique_lock<std::mutex> lock(g_mutex, std::try_to_lock);
    if (!lock.owns_lock()) return false;
    return fire_aim_override_locked(pc, params);
}

void set_fire_hook_ready(bool ready) {
    std::lock_guard<std::mutex> lock(g_mutex);
    g_fireHookReady = ready;
}

void set_pump_hook_ready(bool ready) { g_pumpHookReady.store(ready, std::memory_order_release); }
void set_pump_hook_target(uintptr_t addr) {
    g_pumpHookTarget.store(addr, std::memory_order_release);
    if (!addr) g_pumpHookReady.store(false, std::memory_order_release);
}

uintptr_t process_event_addr() {
    // Called from the Frida JS thread while the game thread may be inside
    // ProcessEvent -> pv_game_pump. Never block on g_mutex here: if the lock is
    // busy, return the cached address (or 0 so the JS poll retries next tick).
    std::unique_lock<std::mutex> lock(g_mutex, std::try_to_lock);
    if (!lock.owns_lock()) return g_processEvent.load(std::memory_order_acquire);
    if (!g_inited) ensure_init_locked();
    resolve_process_event_locked();
    return g_processEvent.load(std::memory_order_acquire);
}

}  // namespace pvsdk

extern "C" __attribute__((visibility("default"))) int pv_fire_params(void* pc, void* params) {
    return pvsdk::fire_aim_override(reinterpret_cast<uintptr_t>(pc), reinterpret_cast<uintptr_t>(params)) ? 1 : 0;
}

extern "C" __attribute__((visibility("default"))) void pv_fire_hook_ready(int ready) {
    pvsdk::set_fire_hook_ready(ready != 0);
}

extern "C" __attribute__((visibility("default"))) void pv_pump_hook_ready(int ready) {
    pvsdk::set_pump_hook_ready(ready != 0);
}

extern "C" __attribute__((visibility("default"))) void* pv_process_event_addr() {
    return reinterpret_cast<void*>(pvsdk::process_event_addr());
}

extern "C" __attribute__((visibility("default"))) void pv_set_pump_target(void* addr) {
    pvsdk::set_pump_hook_target(reinterpret_cast<uintptr_t>(addr));
}

extern "C" __attribute__((visibility("default"))) void pv_game_pump() { pvsdk::game_pump(); }
