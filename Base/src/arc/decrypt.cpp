// C++20, Windows x64, BasePanel: ARC Raiders (PioneerGame.exe CL-1479628) live decrypt.
// Port of the verified new_UEDumper.lua / fname_live.py formulas plus the live
// FObfuscatedString player-name cipher recovered from CL-1479628 memory.
#include "decrypt.h"
#include "Global.h"
#include "MemoryController.h"
#include "../dma_api.h"
#include "arc_dec8.h"
#include <algorithm>
#include <cstring>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace arc_live {
namespace {

constexpr std::uint64_t kM64 = 0xFFFFFFFFFFFFFFFFULL;
constexpr std::uint32_t kM32 = 0xFFFFFFFFu;

inline std::uint64_t rol64(std::uint64_t x, unsigned r) {
    r &= 63u;
    if (r == 0) return x;
    return (x << r) | (x >> (64u - r));
}

inline std::uint32_t rol32(std::uint32_t x, unsigned r) {
    r &= 31u;
    if (r == 0) return x;
    return (x << r) | (x >> (32u - r));
}

inline std::uint64_t bswap64(std::uint64_t x) {
    return ((x & 0x00000000000000FFULL) << 56) | ((x & 0x000000000000FF00ULL) << 40) |
           ((x & 0x0000000000FF0000ULL) << 24) | ((x & 0x00000000FF000000ULL) << 8) |
           ((x & 0x000000FF00000000ULL) >> 8) | ((x & 0x0000FF0000000000ULL) >> 24) |
           ((x & 0x00FF000000000000ULL) >> 40) | ((x & 0xFF00000000000000ULL) >> 56);
}

inline std::uint32_t bswap32(std::uint32_t x) {
    return ((x & 0x000000FFu) << 24) | ((x & 0x0000FF00u) << 8) |
           ((x & 0x00FF0000u) >> 8) | ((x & 0xFF000000u) >> 24);
}

std::uint64_t clmul64(std::uint64_t a, std::uint64_t b) {
    std::uint64_t r = 0;
    for (unsigned i = 0; i < 64; ++i) {
        if ((b >> i) & 1ULL) r ^= (a << i);
    }
    return r;
}

inline std::uint16_t lane16(std::uint64_t v, unsigned i) {
    return static_cast<std::uint16_t>((v >> (16u * i)) & 0xFFFFu);
}

inline std::uint64_t pack4(std::uint16_t a, std::uint16_t b,
                           std::uint16_t c, std::uint16_t d) {
    return static_cast<std::uint64_t>(a) |
           (static_cast<std::uint64_t>(b) << 16) |
           (static_cast<std::uint64_t>(c) << 32) |
           (static_cast<std::uint64_t>(d) << 48);
}

inline std::uint64_t lane_op_lshift(std::uint64_t v, unsigned shift) {
    return pack4(static_cast<std::uint16_t>(lane16(v, 0) << shift),
                 static_cast<std::uint16_t>(lane16(v, 1) << shift),
                 static_cast<std::uint16_t>(lane16(v, 2) << shift),
                 static_cast<std::uint16_t>(lane16(v, 3) << shift));
}

inline std::uint64_t lane_op_lshr(std::uint64_t v, unsigned shift) {
    return pack4(static_cast<std::uint16_t>(lane16(v, 0) >> shift),
                 static_cast<std::uint16_t>(lane16(v, 1) >> shift),
                 static_cast<std::uint16_t>(lane16(v, 2) >> shift),
                 static_cast<std::uint16_t>(lane16(v, 3) >> shift));
}

struct GnPlan {
    std::uint64_t a1{}, a2{}, v43{}, v44{};
};

GnPlan gn_plan(std::uint32_t index, bool flag_zero) {
    const std::uint64_t base = globals::target_base;
    const std::uint64_t C1 = 0x8E586CA9464EA642ULL;
    const std::uint64_t v1 = (C1 ^ static_cast<std::uint64_t>(index)) & kM64;
    const std::uint64_t v2 = lane_op_lshift(v1, 3);
    const std::uint64_t v3 = lane_op_lshift(C1, 3);
    const std::uint64_t v4 = (v2 | lane_op_lshr(v1, 13)) & kM64;
    const std::uint64_t v5 = (v3 | lane_op_lshr(C1, 13)) & kM64;
    const std::uint16_t v6 = static_cast<std::uint16_t>(((v4 >> 32) | (v5 << 32)) & 0xFFFFu);
    const std::uint16_t v7 = static_cast<std::uint16_t>(v4 & 0xFFFFu);
    const std::uint16_t v8 = static_cast<std::uint16_t>(((v4 >> 48) | (v5 << 16)) & 0xFFFFu);
    const std::uint16_t v9 = static_cast<std::uint16_t>(((v4 >> 16) | (v5 << 48)) & 0xFFFFu);
    const std::uint64_t v10 = pack4(static_cast<std::uint16_t>(v9 << 14),
                                    static_cast<std::uint16_t>(v8 << 14),
                                    static_cast<std::uint16_t>(v7 << 14),
                                    static_cast<std::uint16_t>(v6 << 14));
    const std::uint64_t v11 = pack4(static_cast<std::uint16_t>(lane16(v5, 0) << 14),
                                    static_cast<std::uint16_t>(lane16(v5, 1) << 14),
                                    static_cast<std::uint16_t>(lane16(v5, 2) << 14),
                                    static_cast<std::uint16_t>(lane16(v5, 3) << 14));
    const std::uint64_t v12 = (v10 | pack4(v9 >> 2, v8 >> 2, v7 >> 2, v6 >> 2)) & kM64;
    const std::uint64_t v13 = (v11 | lane_op_lshr(v5, 2)) & kM64;
    const std::uint64_t v14 = lane_op_lshift(v12, 2);
    const std::uint64_t v15 = lane_op_lshift(v13, 2);
    const std::uint64_t v16 = (v14 | lane_op_lshr(v12, 14)) & kM64;
    const std::uint64_t v17 = (v15 | lane_op_lshr(v13, 14)) & kM64;
    const std::uint16_t v18 = static_cast<std::uint16_t>(((v16 >> 48) | (v17 << 16)) & 0xFFFFu);
    const std::uint16_t v19 = static_cast<std::uint16_t>(((v16 >> 32) | (v17 << 32)) & 0xFFFFu);
    const std::uint16_t v20 = static_cast<std::uint16_t>(v16 & 0xFFFFu);
    const std::uint64_t v21 = pack4(static_cast<std::uint16_t>(v19 << 13),
                                    static_cast<std::uint16_t>(v20 << 13),
                                    static_cast<std::uint16_t>(v19 << 13),
                                    static_cast<std::uint16_t>(v18 << 13));
    std::uint64_t v23 = ((v21 | pack4(v19 >> 3, v20 >> 3, v19 >> 3, v18 >> 3)) ^ C1) & kM64;
    std::uint64_t v25 = ((((v23 & 0xFFFFu) | (((v23 >> 16) & 0xFFFFu) << 16)) ^ C1) & kM64);
    const std::uint64_t v26 = lane_op_lshift(v25, 3);
    const std::uint64_t v27 = (v26 | lane_op_lshr(v25, 13)) & kM64;
    const std::uint16_t v28 = static_cast<std::uint16_t>(((v27 >> 32) | (v5 << 32)) & 0xFFFFu);
    const std::uint16_t v29 = static_cast<std::uint16_t>(v27 & 0xFFFFu);
    const std::uint16_t v30 = static_cast<std::uint16_t>(((v27 >> 48) | (v5 << 16)) & 0xFFFFu);
    const std::uint16_t v31 = static_cast<std::uint16_t>(((v27 >> 16) | (v5 << 48)) & 0xFFFFu);
    const std::uint64_t v32 = pack4(static_cast<std::uint16_t>(v31 << 14),
                                    static_cast<std::uint16_t>(v30 << 14),
                                    static_cast<std::uint16_t>(v29 << 14),
                                    static_cast<std::uint16_t>(v28 << 14));
    const std::uint64_t v33 = (v32 | pack4(v31 >> 2, v30 >> 2, v29 >> 2, v28 >> 2)) & kM64;
    const std::uint64_t v34 = lane_op_lshift(v33, 2);
    const std::uint64_t v35 = (v34 | lane_op_lshr(v33, 14)) & kM64;
    const std::uint16_t v36 = static_cast<std::uint16_t>(((v35 >> 48) | (v17 << 16)) & 0xFFFFu);
    const std::uint16_t v37 = static_cast<std::uint16_t>(((v35 >> 32) | (v17 << 32)) & 0xFFFFu);
    const std::uint16_t v38 = static_cast<std::uint16_t>(v35 & 0xFFFFu);
    const std::uint64_t v39 = pack4(static_cast<std::uint16_t>(v37 << 13),
                                    static_cast<std::uint16_t>(v38 << 13),
                                    static_cast<std::uint16_t>(v37 << 13),
                                    static_cast<std::uint16_t>(v36 << 13));

    const bool b40 = flag_zero;
    const std::uint64_t v41 = b40 ? 0ULL : 1ULL;
    const std::uint64_t v42 = (ArcLive::kNameRollAnchorConst +
        ((v41 ? (base + 0x2E0CAAULL) : (base + 0x2E0C97ULL)) + 7ULL)) & kM64;
    const std::uint64_t v43 = ((((0x0DAD6048B49E36D0ULL ^ v42) | 1ULL) * v42) & kM64);
    const std::uint64_t v44 = (((v39 | pack4(v37 >> 3, v38 >> 3, v37 >> 3, v36 >> 3)) ^
        ((0x2B4D9BEAULL + v43) & kM32)) & kM64);
    const std::uint64_t v45 = ((((v44 & kM32) >> 8) & 0xFFFF00ULL) & kM64);
    const std::uint64_t v46 = (v45 + (base + ArcLive::kNamePoolRva) + 0x3050ULL) & kM64;
    std::uint32_t t = (rol32(static_cast<std::uint32_t>(v46), 22) * 0x01000193u) & kM32;
    t = (t + 0xD6708D46u) & kM32;
    t = (rol32(t, 19) * 0x01000193u + static_cast<std::uint32_t>(v46 >> 32)) & kM32;
    const std::uint32_t v47 = t;
    t = (rol32((v47 + 0xD6708D46u) & kM32, 22) * 0x01000193u) & kM32;
    t = (t + 0xD6708D46u) & kM32;
    t = ((t >> 13) * 0x01000193u) & kM32;
    const std::uint32_t v48 = (t + 0xD6708D46u) & kM32;
    const std::uint32_t v49 = ((v48 >> 16) ^ v48) & kM32;
    const std::uint64_t v50 = (base + ArcLive::kNamePoolRva + v45) & kM64;
    const std::uint64_t v51 = ((static_cast<std::uint64_t>((v49 + 1u) & 7u) << 5) + v50 + 0x3060ULL) & kM64;
    const std::uint64_t v57 = ((static_cast<std::uint64_t>(v49 & 7u) << 5) + v50 + 0x3060ULL) & kM64;
    return {v51, v57, v43, v44};
}

std::uint64_t gn_decode(const GnPlan& p, std::uint64_t v52, std::uint64_t v53,
                        std::uint64_t v58, std::uint64_t v59) {
    const std::uint64_t v54 = (clmul64(0xA2AFD7D446AD5991ULL, v52) ^ v53) & kM64;
    const std::uint64_t v56 = (0xAFABDE9DA2A7D554ULL + p.v43) & kM64;
    const std::uint64_t v60 = (clmul64(0xA2AFD7D446AD5991ULL, v58) ^ v59) & kM64;
    const std::uint64_t v62 = ((clmul64(0xCBA0BC9F0D040949ULL, v60) ^ v58) ^ v56) & kM64;
    const std::uint64_t x1 = (rol64(v62, 36) * 0x100000001B3ULL + 0x542162887EF4B986ULL) & kM64;
    const std::uint64_t x2 = (rol64(x1, 29) * 0x100000001B3ULL + 0x542162887EF4B986ULL) & kM64;
    const std::uint64_t v63 = (clmul64(0xCBA0BC9F0D040949ULL, v54) ^ v52 ^ v56 ^ x2) & kM64;
    std::uint64_t v64 = (((v63 + v62) & kM64) + ((p.v44 & 0xFFFFULL) * 2ULL)) & kM64;
    v64 = (v64 ^ 0x2BBBDBD7ULL) & kM64;
    const std::uint64_t v65 = (0x2437685B352E6FA9ULL ^
        (0xF326AEF7352E6FA9ULL ^ (0xCA7D8700000000ULL ^ bswap64(v64)))) & kM64;
    return bswap64(v65);
}

std::uint64_t gn_entry(std::uint32_t index) {
    const std::uint64_t base = globals::target_base;
    std::uint8_t flag = 0;
    if (!read_u8(base + ArcLive::kNamePoolFlagRva, flag)) return 0;
    const GnPlan plan = gn_plan(index, flag == 0);
    std::uint64_t v52 = 0, v53 = 0, v58 = 0, v59 = 0;
    if (!read_u64(plan.a1, v52) || !read_u64(plan.a1 + 8, v53)) return 0;
    if (!read_u64(plan.a2, v58) || !read_u64(plan.a2 + 8, v59)) return 0;
    return gn_decode(plan, v52, v53, v58, v59);
}

// C3348D0 handler used by GObjects.Address (inputs at BASE+0xF80A440/448).
std::uint64_t gobjects_call1(std::uint64_t base) {
    std::uint64_t v1 = 0, v2 = 0;
    if (!read_u64(base + ArcLive::kGObjectsInput0Rva, v2) ||
        !read_u64(base + ArcLive::kGObjectsInput1Rva, v1)) return 0;
    const std::uint64_t v3 = v2;
    const std::uint64_t v4 = v1;
    const std::uint64_t mask = 0x94F8997992371859ULL;
    const std::uint64_t inv = 0x6B0766866DC8E7A6ULL;
    const std::uint64_t v5 = (((v3 & mask) | ((~v3) & inv)) ^ 0xABA3E25AC5D2A733ULL) & kM64;
    const std::uint64_t v6 = (((v4 & mask) | ((~v4) & inv)) ^ 0xABA3E25AC5D2A733ULL) & kM64;
    const std::uint64_t v7 = rol64(v5, 55);
    const std::uint64_t v8 = rol64(v6, 55);
    const std::uint64_t v9 =
        ((((v7 >> 40) | (v8 << 24)) & 0xFFULL) |
         (((((v7 >> 24) | (v8 << 40)) & 0xFFULL) << 8)) |
         (((((v7 >> 48) | (v8 << 16)) & 0xFFULL) << 16)) |
         (((((v7 >> 32) | (v8 << 32)) & 0xFFULL) << 24)) |
         (((v7 & 0xFFULL) << 32)) |
         (((((v7 >> 56) | (v8 << 8)) & 0xFFULL) << 40)) |
         (((((v7 >> 16) | (v8 << 48)) & 0xFFULL) << 48)) |
         (((((v7 >> 8) | (v8 << 56)) & 0xFFULL) << 56))) & kM64;
    return (0x7DE26433B10ED087ULL ^ v9) & kM64;
}

// C3347E0 handler used by GObjects.Address (inputs at BASE+0xF80A480/488).
std::uint64_t gobjects_call2(std::uint64_t base) {
    std::uint64_t v1 = 0, v2 = 0;
    if (!read_u64(base + ArcLive::kGObjectsInput2Rva, v1) ||
        !read_u64(base + ArcLive::kGObjectsInput3Rva, v2)) return 0;
    std::uint64_t t = (rol64((0x0E6050EC80E08551ULL + v1) & kM64, 41) *
        0x44628583F217AAFL + 0x218201F9D042856ULL) & kM64;
    const std::uint64_t v2b = (t ^ v2) & kM64;
    const std::uint64_t t2 = (rol64((0xF19FAB233F217AAEULL + v2b) & kM64, 23) *
        0x44628583F217AAFULL + 0x218201F9D042856ULL) & kM64;
    return (0x581EE7951015212EULL ^ (t2 ^ v1)) & kM64;
}

std::uint32_t uobject_slot_index(std::uint64_t object) {
    const std::uint64_t v1 = (object + 0x10ULL) & kM64;
    const std::uint32_t low = static_cast<std::uint32_t>(v1);
    const std::uint32_t high = static_cast<std::uint32_t>(v1 >> 32);
    std::uint32_t a = rol32(low, 24);
    const std::uint32_t t = a * 0x01000193u + 0x3F7CF719u;
    const std::uint32_t v2 = (high + rol32(t, 16) * 0x01000193u) & kM32;
    std::uint32_t u = rol32((v2 + 0x3F7CF719u) & kM32, 24) * 0x01000193u;
    u = (u + 0x3F7CF719u) & kM32;
    const std::uint32_t v3 = (rol32(u, 16) * 0x01000193u + 0x3F7CF719u) & kM32;
    return ((v3 >> 16) ^ v3) & 3u;
}

std::mutex g_cache_mutex;
std::unordered_map<std::uint32_t, std::string> g_fname_cache;
std::uint16_t g_fname_narrow_keys[64]{};
std::uint16_t g_fname_wide_keys[64]{};
std::uint64_t g_fname_keys_base = 0;
bool g_fname_keys_ready = false;
std::uint64_t g_gobjects_addr = 0;
std::uint64_t g_gobjects_cached_base = 0;

inline unsigned rot_range(unsigned c, unsigned lo, unsigned hi, int n) {
    if (c < lo || c > hi) return c;
    const int len = static_cast<int>(hi - lo + 1);
    int d = static_cast<int>(c - lo) + n;
    d %= len;
    if (d < 0) d += len;
    return lo + static_cast<unsigned>(d);
}

inline void append_utf8(std::string& out, std::uint32_t cp) {
    if (cp <= 0x7Fu) {
        out.push_back(static_cast<char>(cp));
    } else if (cp <= 0x7FFu) {
        out.push_back(static_cast<char>(0xC0u | (cp >> 6)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else if (cp <= 0xFFFFu) {
        out.push_back(static_cast<char>(0xE0u | (cp >> 12)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    } else {
        out.push_back(static_cast<char>(0xF0u | (cp >> 18)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 12) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | ((cp >> 6) & 0x3Fu)));
        out.push_back(static_cast<char>(0x80u | (cp & 0x3Fu)));
    }
}

} // namespace

bool read_u64(std::uint64_t address, std::uint64_t& out) {
    return mem.Read(address, &out, sizeof(out));
}
bool read_u32(std::uint64_t address, std::uint32_t& out) {
    return mem.Read(address, &out, sizeof(out));
}
bool read_u16(std::uint64_t address, std::uint16_t& out) {
    return mem.Read(address, &out, sizeof(out));
}
bool read_u8(std::uint64_t address, std::uint8_t& out) {
    return mem.Read(address, &out, sizeof(out));
}
bool read_bytes(std::uint64_t address, void* out, std::size_t size) {
    return size != 0 && mem.Read(address, out, size);
}

bool is_user_pointer(std::uint64_t p) {
    return p >= 0x10000ULL && p < 0x800000000000ULL && (p & 7ULL) == 0;
}

std::uint64_t decrypt_gobjects_address() {
    const std::uint64_t base = globals::target_base;
    if (!base) return 0;
    {
        std::lock_guard<std::mutex> lock(g_cache_mutex);
        if (g_gobjects_addr && g_gobjects_cached_base == base)
            return g_gobjects_addr;
    }
    const std::uint64_t v1 = gobjects_call1(base);
    if (!v1) return 0;
    const std::uint64_t v2 = ((rol64((rol64(v1, 35) * 0x100000001B3ULL +
        0x55114278178C5173ULL) & kM64, 39) * 0x100000001B3ULL +
        0x55114278178C5173ULL) & kM64);
    const std::uint64_t v3 = gobjects_call2(base);
    const std::uint64_t addr = (((v3 ^ v2) & kM64) + v1) & kM64;
    // The per-launch .data inputs are decoded by a handler variant selected at
    // process start; a stale formula can yield a non-canonical address. Never
    // cache an implausible pointer so the VAD fallback resolver can run.
    if (!is_user_pointer(addr)) return 0;
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    g_gobjects_addr = addr;
    g_gobjects_cached_base = base;
    return addr;
}

bool read_gobjects_info(std::uint64_t& objects_chunks, std::uint32_t& num_elements) {
    objects_chunks = 0;
    num_elements = 0;
    const std::uint64_t base = globals::target_base;
    const std::uint64_t addr = decrypt_gobjects_address();
    if (!base || !addr) return false;
    std::uint64_t raw_objects = 0;
    std::uint32_t raw_count = 0;
    if (!read_u64(addr + ArcLive::kGObjectsObjectsOffset, raw_objects)) return false;
    if (!read_u32(addr + ArcLive::kGObjectsNumElementsOffset, raw_count)) return false;
    objects_chunks = bswap64(raw_objects ^ ArcLive::kGObjectsObjectsXor);
    num_elements = bswap32(raw_count ^ ArcLive::kGObjectsCountXor);
    if (!is_user_pointer(objects_chunks)) return false;
    if (num_elements < 1000u || num_elements > ArcLive::kGObjectsMaxElements) return false;
    return true;
}

std::uint32_t object_slot_index(std::uint64_t object) {
    return uobject_slot_index(object);
}

std::uint64_t object_class(std::uint64_t object) {
    if (!is_user_pointer(object)) return 0;
    const std::uint32_t slot = uobject_slot_index(object);
    std::uint64_t raw = 0;
    if (!read_u64(object + (static_cast<std::uint64_t>(slot) << 5) +
        ArcLive::kUObjectSlotBase, raw)) return 0;
    const std::uint64_t cls = (raw ^ ArcLive::kUObjectSlotsXor) & kM64;
    return is_user_pointer(cls) ? cls : 0;
}

std::string object_name(std::uint64_t object) {
    if (!is_user_pointer(object)) return {};
    const std::uint32_t s = uobject_slot_index(object);
    const std::uint32_t slot = s ^ 2u;
    std::uint64_t raw = 0;
    if (!read_u64(object + (static_cast<std::uint64_t>(slot) << 5) +
        ArcLive::kUObjectSlotBase, raw)) return {};
    const std::uint64_t decoded = (raw ^ ArcLive::kUObjectSlotsXor) & kM64;
    const std::uint32_t index = static_cast<std::uint32_t>(decoded >> 32);
    const std::uint32_t number = static_cast<std::uint32_t>(decoded & kM32);
    std::string name = fname_string(index);
    if (!name.empty() && number > 0 && number <= 0xFFFFu)
        name += "_" + std::to_string(number);
    return name;
}

std::string class_name(std::uint64_t object) {
    const std::uint64_t cls = object_class(object);
    return cls ? object_name(cls) : std::string{};
}

std::string fname_string(std::uint32_t index) {
    if (!index || !globals::target_base) return {};
    {
        std::lock_guard<std::mutex> lock(g_cache_mutex);
        const auto it = g_fname_cache.find(index);
        if (it != g_fname_cache.end()) return it->second;
    }
    const std::uint64_t entry = gn_entry(index);
    std::string out;
    // FName entries are packed and NOT 8-byte aligned; do not use is_user_pointer here.
    if (entry < 0x10000ULL || entry >= 0x7FFFFFFFFFFFULL) return {};
    std::uint16_t header = 0;
    if (!read_u16(entry, header) || !header) return {};
    const bool wide = (header & 0x8000u) != 0;
    const std::uint32_t x = (((static_cast<std::uint32_t>(header) >> 5) & 0x1Fu) |
        ((static_cast<std::uint32_t>(header) << 5) & 0x3E0u));
    std::uint32_t length = wide ? (x / 2u) : x;
    if (length > 256u) length = 256u;
    if (length == 0) return {};
    const std::uint64_t base = globals::target_base;
    std::uint16_t narrow_keys[64]{};
    std::uint16_t wide_keys[64]{};
    bool keys_ok = false;
    {
        std::lock_guard<std::mutex> lock(g_cache_mutex);
        if (!g_fname_keys_ready || g_fname_keys_base != base) {
            const std::uint64_t nb = (ArcLive::kNameNarrowKeyTableRvaLow +
                (base + ArcLive::kNameNarrowKeyBaseRva) + 7ULL + 0x48ULL) & kM64;
            const std::uint64_t wb = (base + ArcLive::kNameWideKeyTableRva + 0x48ULL) & kM64;
            if (read_bytes(nb, g_fname_narrow_keys, sizeof(g_fname_narrow_keys)) &&
                read_bytes(wb, g_fname_wide_keys, sizeof(g_fname_wide_keys))) {
                g_fname_keys_base = base;
                g_fname_keys_ready = true;
            }
        }
        if (g_fname_keys_ready) {
            std::memcpy(narrow_keys, g_fname_narrow_keys, sizeof(narrow_keys));
            std::memcpy(wide_keys, g_fname_wide_keys, sizeof(wide_keys));
            keys_ok = true;
        }
    }
    if (!keys_ok) return {};
    bool complete = true;
    if (!wide) {
        std::vector<std::uint8_t> chars(length, 0);
        if (!read_bytes(entry + 2u, chars.data(), chars.size())) return {};
        out.reserve(length);
        for (std::uint32_t i = 0; i < length; ++i) {
            const std::uint32_t enc_len = (length + i) & kM32;
            const std::uint16_t k = narrow_keys[(0xD04ULL + enc_len) & 0x3Fu];
            const char c = static_cast<char>(((k >> 3) & 0xFFu) ^ chars[i]);
            if (!c) break;
            out.push_back(c);
        }
    } else {
        std::vector<std::uint16_t> chars(length, 0);
        if (!read_bytes(entry + 2u, chars.data(), chars.size() * sizeof(std::uint16_t)))
            return {};
        out.reserve(length * 3u);
        for (std::uint32_t i = 0; i < length; ++i) {
            const std::uint32_t enc_len = (length * 2u + i * 2u) & kM32;
            const std::uint16_t k = wide_keys[(0xD04ULL + (enc_len >> 1)) & 0x3Fu];
            const std::uint16_t c = static_cast<std::uint16_t>(chars[i] ^ k);
            if (!c) break;
            append_utf8(out, c);
        }
    }
    // A failed/partial read must not poison future lookups (especially class
    // names, where an empty cached result hides an entire enemy type).
    if (!complete || out.empty()) return {};
    {
        std::lock_guard<std::mutex> lock(g_cache_mutex);
        g_fname_cache[index] = out;
    }
    return out;
}


namespace {

std::string decode_fname_bytes(bool wide, std::uint32_t length, const std::uint8_t* raw,
    const std::uint16_t* narrow_keys, const std::uint16_t* wide_keys) {
    std::string out;
    if (!raw || !length) return out;
    if (!wide) {
        out.reserve(length);
        for (std::uint32_t i = 0; i < length; ++i) {
            const std::uint32_t enc_len = (length + i) & kM32;
            const std::uint16_t k = narrow_keys[(0xD04ULL + enc_len) & 0x3Fu];
            const char c = static_cast<char>(((k >> 3) & 0xFFu) ^ raw[i]);
            if (!c) break;
            out.push_back(c);
        }
    } else {
        const auto* chars = reinterpret_cast<const std::uint16_t*>(raw);
        out.reserve(length * 3u);
        for (std::uint32_t i = 0; i < length; ++i) {
            const std::uint32_t enc_len = (length * 2u + i * 2u) & kM32;
            const std::uint16_t k = wide_keys[(0xD04ULL + (enc_len >> 1)) & 0x3Fu];
            const std::uint16_t c = static_cast<std::uint16_t>(chars[i] ^ k);
            if (!c) break;
            append_utf8(out, c);
        }
    }
    return out;
}

bool copy_or_load_fname_keys(std::uint16_t* narrow_keys, std::uint16_t* wide_keys) {
    const std::uint64_t base = globals::target_base;
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    if (!g_fname_keys_ready || g_fname_keys_base != base) {
        const std::uint64_t nb = (ArcLive::kNameNarrowKeyTableRvaLow +
            (base + ArcLive::kNameNarrowKeyBaseRva) + 7ULL + 0x48ULL) & kM64;
        const std::uint64_t wb = (base + ArcLive::kNameWideKeyTableRva + 0x48ULL) & kM64;
        if (read_bytes(nb, g_fname_narrow_keys, sizeof(g_fname_narrow_keys)) &&
            read_bytes(wb, g_fname_wide_keys, sizeof(g_fname_wide_keys))) {
            g_fname_keys_base = base;
            g_fname_keys_ready = true;
        }
    }
    if (!g_fname_keys_ready) return false;
    std::memcpy(narrow_keys, g_fname_narrow_keys, sizeof(g_fname_narrow_keys));
    std::memcpy(wide_keys, g_fname_wide_keys, sizeof(g_fname_wide_keys));
    return true;
}

} // namespace

// Resolves many FName indices in a few scatter batches (base flag once, the
// four vault qwords per index, entry headers, entry characters) instead of
// 7 serial DMA round trips per name.
void fname_strings_batch(const std::vector<std::uint32_t>& indices,
    std::vector<std::string>& out) {
    out.assign(indices.size(), {});
    if (indices.empty()) return;
    std::vector<std::string> cached(indices.size());
    std::unordered_map<std::uint32_t, std::size_t> unique_pos;
    std::vector<std::uint32_t> unique;
    {
        std::lock_guard<std::mutex> lock(g_cache_mutex);
        for (std::size_t i = 0; i < indices.size(); ++i) {
            const std::uint32_t idx = indices[i];
            if (!idx) continue;
            const auto it = g_fname_cache.find(idx);
            if (it != g_fname_cache.end()) {
                cached[i] = it->second;
                continue;
            }
            if (unique_pos.emplace(idx, unique.size()).second) unique.push_back(idx);
        }
    }
    std::vector<std::string> resolved(unique.size());
    if (!unique.empty()) {
        const std::uint64_t base = globals::target_base;
        std::uint8_t flag = 0;
        if (base && read_u8(base + ArcLive::kNamePoolFlagRva, flag)) {
            struct Work {
                GnPlan plan{};
                std::uint64_t v52{}, v53{}, v58{}, v59{};
                std::uint64_t entry{};
                std::uint16_t header{};
                bool wide{};
                std::uint32_t len{};
                bool entry_ok{};
                std::vector<std::uint8_t> chars;
            };
            std::vector<Work> work(unique.size());
            std::vector<DmaRequest> reqs;
            reqs.reserve(unique.size() * 4);
            auto add = [&](std::uint64_t address, void* data, std::uint32_t size) {
                DmaRequest r{};
                r.address = address;
                r.data = data;
                r.size = size;
                r.bytesRead = 0;
                reqs.push_back(r);
            };
            for (std::size_t i = 0; i < unique.size(); ++i) {
                work[i].plan = gn_plan(unique[i], flag == 0);
                add(work[i].plan.a1, &work[i].v52, 8);
                add(work[i].plan.a1 + 8, &work[i].v53, 8);
                add(work[i].plan.a2, &work[i].v58, 8);
                add(work[i].plan.a2 + 8, &work[i].v59, 8);
            }
            mem.ReadBatch(reqs.data(), static_cast<unsigned>(reqs.size()));
            std::vector<DmaRequest> hreqs;
            hreqs.reserve(unique.size());
            for (std::size_t i = 0; i < unique.size(); ++i) {
                const DmaRequest& r0 = reqs[i * 4];
                if (r0.bytesRead != 8 || reqs[i * 4 + 1].bytesRead != 8 ||
                    reqs[i * 4 + 2].bytesRead != 8 || reqs[i * 4 + 3].bytesRead != 8)
                    continue;
                const std::uint64_t entry = gn_decode(work[i].plan, work[i].v52,
                    work[i].v53, work[i].v58, work[i].v59);
                if (entry < 0x10000ULL || entry >= 0x7FFFFFFFFFFFULL) continue;
                work[i].entry = entry;
                work[i].entry_ok = true;
                DmaRequest h{};
                h.address = entry;
                h.data = &work[i].header;
                h.size = sizeof(std::uint16_t);
                h.bytesRead = 0;
                hreqs.push_back(h);
            }
            if (!hreqs.empty()) mem.ReadBatch(hreqs.data(), static_cast<unsigned>(hreqs.size()));
            std::vector<DmaRequest> creqs;
            creqs.reserve(unique.size());
            for (std::size_t i = 0; i < unique.size(); ++i) {
                if (!work[i].entry_ok || work[i].header == 0) continue;
                work[i].wide = (work[i].header & 0x8000u) != 0;
                const std::uint32_t x = (((static_cast<std::uint32_t>(work[i].header) >> 5) & 0x1Fu) |
                    ((static_cast<std::uint32_t>(work[i].header) << 5) & 0x3E0u));
                std::uint32_t length = work[i].wide ? (x / 2u) : x;
                if (length > 256u) length = 256u;
                if (length == 0) continue;
                work[i].len = length;
                const std::size_t bytes = static_cast<std::size_t>(length) * (work[i].wide ? 2u : 1u);
                work[i].chars.assign(bytes, 0);
                DmaRequest c{};
                c.address = work[i].entry + 2u;
                c.data = work[i].chars.data();
                c.size = static_cast<std::uint32_t>(bytes);
                c.bytesRead = 0;
                creqs.push_back(c);
            }
            if (!creqs.empty()) mem.ReadBatch(creqs.data(), static_cast<unsigned>(creqs.size()));
            std::uint16_t narrow_keys[64]{};
            std::uint16_t wide_keys[64]{};
            const bool keys_ok = !creqs.empty() && copy_or_load_fname_keys(narrow_keys, wide_keys);
            std::unordered_map<std::uint32_t, std::string> fresh;
            for (std::size_t i = 0; i < unique.size(); ++i) {
                Work& w = work[i];
                if (!w.entry_ok || !w.len || !keys_ok ||
                    w.chars.size() != static_cast<std::size_t>(w.len) * (w.wide ? 2u : 1u))
                    continue;
                std::string name = decode_fname_bytes(w.wide, w.len, w.chars.data(),
                    narrow_keys, wide_keys);
                if (name.empty() || name.size() > 256) continue;
                resolved[i] = name;
                fresh.emplace(unique[i], std::move(name));
            }
            if (!fresh.empty()) {
                std::lock_guard<std::mutex> lock(g_cache_mutex);
                for (auto& kv : fresh) g_fname_cache.emplace(kv.first, kv.second);
                for (std::size_t i = 0; i < unique.size(); ++i) {
                    if (resolved[i].empty()) {
                        const auto it = g_fname_cache.find(unique[i]);
                        if (it != g_fname_cache.end()) resolved[i] = it->second;
                    }
                }
            }
        }
    }
    for (std::size_t i = 0; i < indices.size(); ++i) {
        if (!cached[i].empty()) { out[i] = cached[i]; continue; }
        const std::uint32_t idx = indices[i];
        if (!idx) continue;
        const auto it = unique_pos.find(idx);
        if (it != unique_pos.end() && it->second < resolved.size()) out[i] = resolved[it->second];
    }
}

void object_classes_batch(const std::vector<std::uint64_t>& objects,
    std::vector<std::uint64_t>& classes) {
    classes.assign(objects.size(), 0);
    if (objects.empty()) return;
    std::vector<std::uint64_t> raw(objects.size(), 0);
    std::vector<std::size_t> req_of(objects.size(), static_cast<std::size_t>(-1));
    std::vector<DmaRequest> reqs;
    reqs.reserve(objects.size());
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const std::uint64_t object = objects[i];
        if (!is_user_pointer(object)) continue;
        const std::uint32_t slot = uobject_slot_index(object);
        DmaRequest r{};
        r.address = object + (static_cast<std::uint64_t>(slot) << 5) + ArcLive::kUObjectSlotBase;
        r.data = &raw[i];
        r.size = sizeof(std::uint64_t);
        r.bytesRead = 0;
        req_of[i] = reqs.size();
        reqs.push_back(r);
    }
    if (reqs.empty()) return;
    mem.ReadBatch(reqs.data(), static_cast<unsigned>(reqs.size()));
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const std::size_t ri = req_of[i];
        if (ri == static_cast<std::size_t>(-1) || reqs[ri].bytesRead != sizeof(std::uint64_t))
            continue;
        const std::uint64_t cls = (raw[i] ^ ArcLive::kUObjectSlotsXor) & kM64;
        classes[i] = is_user_pointer(cls) ? cls : 0;
    }
}

void object_names_batch(const std::vector<std::uint64_t>& objects,
    std::vector<std::string>& names) {
    names.assign(objects.size(), {});
    if (objects.empty()) return;
    std::vector<std::uint64_t> raw(objects.size(), 0);
    std::vector<std::size_t> req_of(objects.size(), static_cast<std::size_t>(-1));
    std::vector<DmaRequest> reqs;
    reqs.reserve(objects.size());
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const std::uint64_t object = objects[i];
        if (!is_user_pointer(object)) continue;
        const std::uint32_t slot = uobject_slot_index(object) ^ 2u;
        DmaRequest r{};
        r.address = object + (static_cast<std::uint64_t>(slot) << 5) + ArcLive::kUObjectSlotBase;
        r.data = &raw[i];
        r.size = sizeof(std::uint64_t);
        r.bytesRead = 0;
        req_of[i] = reqs.size();
        reqs.push_back(r);
    }
    if (reqs.empty()) return;
    mem.ReadBatch(reqs.data(), static_cast<unsigned>(reqs.size()));
    std::vector<std::uint32_t> idx_of(objects.size(), 0);
    std::vector<std::uint32_t> num_of(objects.size(), 0);
    std::vector<std::uint32_t> uniq;
    std::unordered_map<std::uint32_t, std::size_t> pos;
    for (std::size_t i = 0; i < objects.size(); ++i) {
        const std::size_t ri = req_of[i];
        if (ri == static_cast<std::size_t>(-1) || reqs[ri].bytesRead != sizeof(std::uint64_t))
            continue;
        const std::uint64_t decoded = (raw[i] ^ ArcLive::kUObjectSlotsXor) & kM64;
        const std::uint32_t index = static_cast<std::uint32_t>(decoded >> 32);
        const std::uint32_t number = static_cast<std::uint32_t>(decoded & kM32);
        if (!index) continue;
        idx_of[i] = index;
        num_of[i] = number;
        if (pos.emplace(index, uniq.size()).second) uniq.push_back(index);
    }
    if (uniq.empty()) return;
    std::vector<std::string> base_names;
    fname_strings_batch(uniq, base_names);
    for (std::size_t i = 0; i < objects.size(); ++i) {
        if (!idx_of[i]) continue;
        const std::size_t up = pos[idx_of[i]];
        if (up >= base_names.size() || base_names[up].empty()) continue;
        names[i] = base_names[up];
        if (num_of[i] > 0 && num_of[i] <= 0xFFFFu)
            names[i] += "_" + std::to_string(num_of[i]);
    }
}

std::string decode_player_name_raw(const std::uint16_t* chars, std::size_t count) {
    if (!chars || count <= 1) return {};
    std::uint32_t state = 0;
    std::string out;
    out.reserve(count);
    for (std::size_t i = 0; i + 1 < count; ++i) {
        const std::uint16_t raw = chars[i];
        if (!raw) break;
        state = ArcLive::kPlayerNameFnv * (state +
            rol32(ArcLive::kPlayerNameFnv * state + ArcLive::kPlayerNameAdd,
                ArcLive::kPlayerNameRot));
        std::uint32_t v = static_cast<std::uint32_t>(raw) ^ (state & 0x1Fu);
        if (v >= 33u && v <= 126u) {
            v = rot_range(v, 33u, 126u, 47);
            v = rot_range(v, 48u, 57u, 5);
            v = rot_range(v, 97u, 122u, 13);
            v = rot_range(v, 65u, 90u, 13);
            v = rot_range(v, 33u, 126u, 47);
        }
        append_utf8(out, v);
    }
    return out;
}

std::string decode_player_name(std::uint64_t player_state, std::uint64_t field_offset) {
    if (!is_user_pointer(player_state) || !field_offset) return {};
    std::uint64_t text_data = 0;
    std::uint32_t count = 0;
    std::uint32_t max_count = 0;
    if (!read_u64(player_state + field_offset, text_data)) return {};
    if (!read_u32(player_state + field_offset + 8, count)) return {};
    read_u32(player_state + field_offset + 12, max_count);
    if (!is_user_pointer(text_data) || count <= 1 || count > 64 || max_count > 4096) return {};
    std::vector<std::uint16_t> chars(count, 0);
    if (!read_bytes(text_data, chars.data(), static_cast<std::size_t>(count) * sizeof(std::uint16_t)))
        return {};
    return decode_player_name_raw(chars.data(), chars.size());
}

// Adopt a GObjects address resolved without the per-launch static decrypt
// handlers (e.g. by scanning low private VAD regions for the object layout).
void adopt_gobjects_address(std::uint64_t addr) {
    if (!is_user_pointer(addr) || !globals::target_base) return;
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    g_gobjects_addr = addr;
    g_gobjects_cached_base = globals::target_base;
}

void forget_gobjects_address() {
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    g_gobjects_addr = 0;
    g_gobjects_cached_base = 0;
}

void reset_caches() {
    std::lock_guard<std::mutex> lock(g_cache_mutex);
    g_fname_cache.clear();
    g_fname_keys_ready = false;
    g_fname_keys_base = 0;
    g_gobjects_addr = 0;
    g_gobjects_cached_base = 0;
}

} // namespace arc_live
