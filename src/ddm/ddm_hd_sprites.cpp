#include "ddm_hd_sprites.h"
#include "ddm.h"
#include "ddm_hd.h"
#include "../config.h"
#include "../diag.h"
#include "../logger.h"
#include "../memory_opt.h"
#include "../motion_smooth.h"
#include "../timing.h"

#include <MinHook.h>
#include <emmintrin.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <list>
#include <mutex>
#include <new>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace DDM::HD::Sprites {
namespace {
    constexpr uintptr_t kAddrDecode        = 0x00504CD0; // bank->Decode(lock*, frame, tone), ret 0xC
    constexpr uintptr_t kAddrDecodeMaskedA = 0x00504EB0; // (lock*, frame, x), ret 0xC
    constexpr uintptr_t kAddrDecodeMaskedB = 0x00504F70; // (lock*, frame, x, y), ret 0x10
    constexpr uintptr_t kAddrShadowColor   = 0x004D2340; // engine->Color(index), ret 4
    constexpr uintptr_t kAddrEngine2       = 0x006C0A88;
    constexpr uintptr_t kAddrSpanMask      = 0x006C11C8;
    constexpr uint16_t  kKey = 0x07C0, kMarker = 0x001F;
    constexpr size_t    kCacheBudget = 128u * 1024 * 1024;

    // The bank file (RobinHood.dic) holds this many frames. Higher numbers are frames the game
    // makes at run time (0x00505980: a picture of the interface resources, cropped to its
    // content and stored as 16-bit row RLE): the portrait above the selected hero, "Z" above a
    // sleeper, markers ... Their numbers depend on the order of loading, so such a frame is
    // identified by its content - FNV-1a 64 over width, height and the row data - and its
    // upscaled version comes from hd\sprites\_icons (tools\hd\upscale_icons.py).
    constexpr uint32_t  kBankFileFrames = 404855;

    // What the bank's decode function gets as its destination (a locked surface).
    struct LockInfo {
        uint32_t unknown0;
        uint16_t w, h;      // +4, +6
        int32_t  pitch;     // +8
        uint16_t bpp;       // +0xC
        uint16_t pad;
        uint8_t* bits;      // +0x10
    };

    // bank frame table entry (20 bytes): +0 w, +2 h, +8 data, +0x10 flag, +0x12 palette (0xFFFF = lossless)
    struct BankFrame {
        uint16_t w, h;
        uint32_t size;
        void*    data;
        uint32_t offset;
        uint8_t  flag;
        uint8_t  pad;
        uint16_t palette;
    };

    struct Decoded {
        uint32_t frame = 0;
        uint32_t tone = 0;
        uint16_t w = 0, h = 0;       // size of the surface it was decoded into
        uint16_t fw = 0, fh = 0;     // size of the frame
        uint8_t  flag = 0;           // lossless frame whose marker pixels were replaced by the shadow colour
        bool     lossless = false;
        bool     masked = false;     // the game cut occluded parts out of the surface after decoding
        int8_t   checked = 0;        // 0 not yet, 1 the surface matches the HD frame, -1 it does not
        uint64_t content = 0;        // run-time frame: key of its content (0 = a frame of the bank file)
        uint32_t prev = 0;           // the frame the same sprite showed before it changed to this one (= frame: none / unknown)
        uint8_t  age = 0;            // game ticks since that change (0 = it changed in this tick)
        uint8_t  heldPrev = 0;       // how many ticks `prev` stayed (0 = unknown)
        void*    sprite = nullptr;   // the sprite object that decoded it (nullptr: decoded by other code)
    };

    // ---- in-between frames (HDInBetween): hd\sprites\_between\between.idx / between.dat
    // (tools\hd\make_inbetweens.py). A sprite that went from frame A to frame B is drawn, in the
    // pictures of the first half of B's step (1 tick: the first part of the tick; 2 ticks: the
    // first tick ...), with a generated frame half-way between the two - the animation runs at
    // twice its rate. Which sprite a decode belongs to: the sprite object's own method (0x005BBA00)
    // calls the bank's decoder; per sprite object the frame before the last change is remembered.
    constexpr uintptr_t kAddrSpriteDecode = 0x005BBA00;  // sprite->DecodeCurrentFrame(arg*), ret 4
    // Pictures drawn before this point of the tick show the in-between frame. A picture stays on
    // screen until the next one is drawn, so the switch happens on average half a picture period
    // after this point; the tick's own picture comes at ~0.04. Measured with draw traces at
    // 144 Hz: 0.6 -> 4 pictures in-between : 2 the frame, 0.5 -> 59 % : 41 %; 0.45 centres it.
    constexpr float     kBetweenPhase = 0.45f;
    using PFN_SpriteDecode = uint32_t(__fastcall*)(void* sprite, void* edx, void* arg);
    PFN_SpriteDecode o_SpriteDecode = nullptr;
    void* g_spriteNow = nullptr;     // the sprite object that is decoding its frame right now

    // Most animation steps last 2-3 ticks (the .rhs step record: flags + 1 ticks; 2 ticks is the most common
    // length, 1 tick only every fourth step) - shown only in the first part of the first tick, the in-between
    // covered 20 ms of an 80-120 ms step and crouching or fight moves stayed choppy (user report 2026-11-15).
    // Now it stays for the first half of the step: the step's length comes from hd\sprites\_between\between.t
    // (tools\hd\between_motion.py, per pair and direction), else from how long the frame before stayed.
    struct SpriteAnim {
        uint32_t cur = 0, prev = 0;  // the frame now / before the last change (= cur: unknown)
        uint32_t tick = 0;           // the tick of the last decode
        uint32_t since = 0;          // the tick in which `cur` began
        uint32_t held = 0;           // ticks `prev` stayed (0 = unknown)
    };
    std::unordered_map<void*, SpriteAnim> g_anim;
    uint32_t g_tick = 1;             // counts the game ticks' own frames

    // A store's data file, possibly in parts: a file of a GitHub release must be under 2 GB, so
    // the HD packs (tools\hd\..\make_hd_packs.py) cut a large data file into "<name>",
    // "<name>.2", "<name>.3"... The offsets of the index run over the parts as over one file.
    struct DataFile {
        static constexpr int kMaxParts = 8;
        HANDLE   part[kMaxParts] = {};
        uint64_t start[kMaxParts] = {};
        uint64_t size[kMaxParts] = {};
        int      count = 0;
        bool open() const { return count > 0; }
    };

    void CloseData(DataFile& d) {
        for (int i = 0; i < d.count; ++i) CloseHandle(d.part[i]);
        d = DataFile{};
    }

    bool OpenData(DataFile& d, const std::string& path) {
        CloseData(d);
        const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE; // a generator may be appending
        uint64_t total = 0;
        for (int i = 0; i < DataFile::kMaxParts; ++i) {
            const std::string name = i == 0 ? path : path + "." + std::to_string(i + 1);
            HANDLE h = CreateFileA(name.c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (h == INVALID_HANDLE_VALUE) break;
            LARGE_INTEGER sz{};
            if (!GetFileSizeEx(h, &sz)) {
                CloseHandle(h);
                break;
            }
            d.part[d.count] = h;
            d.start[d.count] = total;
            d.size[d.count] = static_cast<uint64_t>(sz.QuadPart);
            total += d.size[d.count];
            ++d.count;
        }
        if (d.count > 1) Logger::Info("HD sprites: %s in %d parts (%.0f MB).", path.c_str(), d.count, static_cast<double>(total) / 1048576.0);
        return d.count > 0;
    }

    // `size` bytes from `offset` over the parts (a frame may cross from one part into the next)
    bool ReadAt(const DataFile& d, uint64_t offset, void* out, uint32_t size) {
        auto* dst = static_cast<uint8_t*>(out);
        for (int i = 0; i < d.count && size > 0; ++i) {
            const int last = d.count - 1;
            if (offset >= d.start[i] + d.size[i] && i < last) continue;
            const uint64_t inPart = offset - d.start[i];
            // the last part takes what lies beyond it too (a generator may be appending to it)
            const uint64_t avail = i < last ? d.size[i] - inPart : static_cast<uint64_t>(size);
            const DWORD n = static_cast<DWORD>((std::min)(static_cast<uint64_t>(size), avail));
            LARGE_INTEGER pos{};
            pos.QuadPart = static_cast<LONGLONG>(inPart);
            DWORD got = 0;
            if (!SetFilePointerEx(d.part[i], pos, nullptr, FILE_BEGIN) || !ReadFile(d.part[i], dst, n, &got, nullptr) || got != n) {
                return false;
            }
            dst += n;
            offset += n;
            size -= n;
        }
        return size == 0;
    }

#pragma pack(push, 1)
    struct BetweenEntry {            // 32 bytes, sorted by (a, b), a < b
        uint32_t a, b;
        uint64_t offset;
        uint32_t size;               // 0 = the generator rejected this pair
        uint16_t w, h;
        int16_t  dxA, dyA, dxB, dyB; // top-left corner of the in-between frame relative to that of frame A / B (HD pixels)
    };
#pragma pack(pop)
    std::vector<BetweenEntry> g_between;
    // Per entry how much the generator's two moved source frames disagreed (colour, 0..254 of 255;
    // 255 = not measured) - hd\sprites\_between\between.q, tools\hd\between_quality.py. The
    // generator accepted up to 32, its own notes call frames up to ~17 clean and 27-36 soft; in
    // the game the soft ones alternated with the sharp HD frames ("now HD, now not", ghosts in
    // fast moves - user report 2026-11-15). Only frames up to HDInBetweenQuality are shown.
    std::vector<uint8_t> g_betweenQ;
    // Per entry how many ticks the frame stays that the animation changes to: [i] going a -> b (the ticks of b),
    // [count + i] going b -> a (the ticks of a); 0 = unknown. hd\sprites\_between\between.t (between_quality.py).
    std::vector<uint8_t> g_betweenHold;
    DataFile g_betweenDat;
    bool   g_betweenTried = false;
    // The level's own animations (DATA\Animations\...: pigeons, crows, ducks, hens, flags, smoke ...; drawn by
    // DirectDraw stretches, see TryStretch) have a store of their own, hd\sprites\_between_anim\ (with the second
    // try below in SherwoodHD-4-klatki-posrednie-2.zip of HD pack 1). Its entries follow the other stores' in the
    // index space of FindBetween / GetBetween (SetOf).
    std::vector<BetweenEntry> g_betweenAnim;
    std::vector<uint8_t> g_betweenAnimQ, g_betweenAnimHold;
    DataFile g_betweenAnimDat;
    // The characters' pairs the first store rejected (big moves: falls, quick strikes, bending down), tried again
    // with other settings of the network (tools\hd\queue_between.ps1): hd\sprites\_between_more\. Searched after
    // the characters' store, before the level animations'.
    std::vector<BetweenEntry> g_betweenMore;
    std::vector<uint8_t> g_betweenMoreQ, g_betweenMoreHold;
    DataFile g_betweenMoreDat;

    // the stores in the order they are searched; the index space of FindBetween / GetBetween runs over them one
    // after the other
    struct BetweenSet {
        std::vector<BetweenEntry>& entries;
        std::vector<uint8_t>& quality;
        std::vector<uint8_t>& hold;
        DataFile& dat;
    };
    constexpr int kBetweenSets = 3;
    BetweenSet SetOf(int i) {
        if (i == 0) return { g_between, g_betweenQ, g_betweenHold, g_betweenDat };
        if (i == 1) return { g_betweenMore, g_betweenMoreQ, g_betweenMoreHold, g_betweenMoreDat };
        return { g_betweenAnim, g_betweenAnimQ, g_betweenAnimHold, g_betweenAnimDat };
    }

    // Where a sprite object's frames were drawn by TryStretch (level HD pixels of the frame's top-left corner).
    // A level animation's movement lies in its frames' offsets (a pigeon's flight, a duck swimming), not in the
    // element's position: the motion smoothing never saw it, the figure jumped every 80-160 ms.
    struct SpritePlace {
        uint32_t cur = 0, prev = 0;  // the frame drawn now / before it
        int cx = 0, cy = 0;          // where `cur` was drawn last
        int px = 0, py = 0;          // where `prev` was drawn last
        uint32_t tick = 0;           // tick of the last draw
    };
    std::unordered_map<void*, SpritePlace> g_places;

    uint32_t Crc32(uint32_t crc, const uint8_t* p, size_t n) {     // as zlib.crc32
        static uint32_t table[256];
        static bool ready = false;
        if (!ready) {
            for (uint32_t i = 0; i < 256; ++i) {
                uint32_t c = i;
                for (int k = 0; k < 8; ++k) c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
                table[i] = c;
            }
            ready = true;
        }
        crc = ~crc;
        while (n--) crc = table[(crc ^ *p++) & 0xFF] ^ (crc >> 8);
        return ~crc;
    }
    std::atomic<bool>     g_betweenOn{ false };
    std::atomic<unsigned> g_betweenDrawn{ 0 };
    std::unordered_map<const uint8_t*, Decoded> g_decoded; // main thread only
    void* g_bank = nullptr;          // the bank object, as seen by the decoder

    // run-time frames: content key per frame number (checked against the data it was made from)
    struct RunTimeFrame {
        const void* data;
        uint16_t    w, h;
        uint32_t    bytes;           // length of the row data
        uint64_t    head;            // its first bytes, to notice a frame that was replaced
        uint64_t    key;             // 0 = not usable
    };
    std::unordered_map<uint32_t, RunTimeFrame> g_runTime;

    using PFN_Decode        = int(__fastcall*)(void* bank, void* edx, LockInfo* lock, uint32_t frame, uint32_t tone);
    using PFN_DecodeMaskedA = int(__fastcall*)(void* bank, void* edx, LockInfo* lock, uint32_t frame, uint32_t a);
    using PFN_DecodeMaskedB = int(__fastcall*)(void* bank, void* edx, LockInfo* lock, uint32_t frame, uint32_t a, uint32_t b);
    PFN_Decode        o_Decode = nullptr;
    PFN_DecodeMaskedA o_DecodeMaskedA = nullptr;
    PFN_DecodeMaskedB o_DecodeMaskedB = nullptr;

    // After decoding, the sprite object cuts out of its surface whatever is hidden behind walls,
    // trees ... (0x005BBA00, the part behind `cmp byte [ebp+0x10], 1`): these two routines write
    // the colour key into the hidden pixels. Both get the lock of the surface as 2nd argument.
    constexpr uintptr_t kAddrCutA = 0x005BBF20; // (rect*, lock*, pos*), ret 0xC
    constexpr uintptr_t kAddrCutB = 0x005BC3C0; // (data*, lock*, pos*, word), ret 0x10
    using PFN_CutA = uint32_t(__fastcall*)(void* sprite, void* edx, void* a, LockInfo* lock, void* pos);
    using PFN_CutB = uint32_t(__fastcall*)(void* sprite, void* edx, void* a, LockInfo* lock, void* pos, uint32_t b);
    PFN_CutA o_CutA = nullptr;
    PFN_CutB o_CutB = nullptr;

    // ---- stores: the one named like the background variant, and "_common" (frames made once
    // for all variants: characters and animations)
    struct IndexEntry {
        uint64_t offset;
        uint32_t size;
        uint16_t w, h;
    };
    struct Store {
        std::string             name;
        std::vector<IndexEntry> index;
        DataFile                dat;
        bool                    tried = false;
    };
    Store       g_stores[2];            // [0] variant, [1] common
    std::string g_variant = "off";

    // upscaled run-time frames, by content key: hd\sprites\_icons\icons.idx / icons.dat
    std::unordered_map<uint64_t, IndexEntry> g_icons;
    DataFile g_iconsDat;
    bool   g_iconsTried = false;

    // ---- frames ready to draw
    // Their pixels live in a heap of their own (docs\MEMORY_2GB.md): freed frames go back to a heap, and a heap keeps
    // its address space - when memory runs short (MemoryOpt's relief) the whole heap is destroyed, which gives it back.
    HANDLE g_cacheHeap = nullptr;
    template <class T> struct CacheAlloc {
        using value_type = T;
        CacheAlloc() = default;
        template <class U> CacheAlloc(const CacheAlloc<U>&) noexcept {}
        T* allocate(size_t n) {
            if (!g_cacheHeap) g_cacheHeap = HeapCreate(0, 0, 0);
            void* p = g_cacheHeap ? HeapAlloc(g_cacheHeap, 0, n * sizeof(T)) : nullptr;
            if (!p) throw std::bad_alloc();
            return static_cast<T*>(p);
        }
        void deallocate(T* p, size_t) noexcept {
            if (p && g_cacheHeap) HeapFree(g_cacheHeap, 0, p);
        }
        template <class U> bool operator==(const CacheAlloc<U>&) const noexcept { return true; }
        template <class U> bool operator!=(const CacheAlloc<U>&) const noexcept { return false; }
    };
    std::vector<uint16_t> g_readScratch;    // a frame as read, before it goes into the cache (main thread)
    void NoRoom() {                         // (logged at the first time and every 1000th after)
        static unsigned s_count = 0;
        if (s_count++ % 1000 == 0) {
            Logger::Warn("HD sprites: no room in the address space for an HD frame (%u times) - drawn as the game draws it.", s_count);
        }
    }

    struct Ready {
        std::vector<uint16_t, CacheAlloc<uint16_t>> px;
        int      w = 0, h = 0;
        std::list<uint64_t>::iterator lru;  // its place in g_lru
        mutable int figX = -1, figY = -1;   // centre of the figure's opaque pixels (FigureCentre; -1 = not yet)
    };
    std::unordered_map<uint64_t, Ready> g_ready;   // frames with an HD version; key: frame | shadow colour << 32
    std::list<uint64_t> g_lru;                     // their keys, the one used longest ago first
    size_t   g_readyBytes = 0;
    // keys without an HD version: no file access on every draw (emptied when large - a key that comes back is asked
    // again). Kept apart from g_ready: as zero-byte entries there they made every eviction scan them (audit 2026-11-22).
    std::unordered_set<uint64_t> g_readyMissing;

    void ForgetReady() {
        g_ready.clear();
        g_lru.clear();
        g_readyBytes = 0;
        g_readyMissing.clear();
        if (g_cacheHeap) {                  // no frame left in it: its address space goes back to the system
            HeapDestroy(g_cacheHeap);
            g_cacheHeap = nullptr;
        }
    }

    // a frame used now: last in the eviction order
    const Ready* Touch(Ready& r) {
        g_lru.splice(g_lru.end(), g_lru, r.lru);
        return &r;
    }

    const Ready* AddReady(uint64_t key, Ready&& r) {
        g_readyBytes += r.px.size() * 2;
        Ready& e = g_ready.insert_or_assign(key, std::move(r)).first->second;
        e.lru = g_lru.insert(g_lru.end(), key);
        return &e;
    }

    void NoteMissing(uint64_t key) {
        if (g_readyMissing.size() > 60000) g_readyMissing.clear();
        g_readyMissing.insert(key);
    }
    std::atomic<unsigned> g_drawn{ 0 };
    bool g_cutKnown = false; // the routines that cut occluded parts out of a sprite are hooked

    // A frame is only used if its colours agree with what the game decoded (mean difference of
    // the sampled pixels per channel, of 255). Largest value among accepted frames: "stat" of the harness.
    constexpr double kMaxColourDiff = 36.0;
    double g_worstColourDiff = 0.0;

    // test harness: list of the frames the sprite surfaces hold right now
    std::mutex        g_dumpLock;
    std::string       g_dumpPath;
    std::atomic<bool> g_dumpWanted{ false };
    // test harness: all run-time frames of the bank, as the game holds them -> binary file
    std::string       g_runTimeDumpPath;
    std::atomic<bool> g_runTimeDumpWanted{ false };
    // test harness: what is magnified 2x WITHOUT an upscaled frame, counted over some game ticks
    struct Miss {
        uint32_t frame;      // 0xFFFFFFFF = a surface the decoder did not fill
        uint16_t w, h;
        uint8_t  path;       // 0 DirectDraw stretch, 1 the game's own routine, 2 DirectDraw mirrored
        uint8_t  why;        // 0 unknown surface, 1 no upscaled frame, 2 does not look like it
        uint64_t content;
        bool operator==(const Miss& o) const {
            return frame == o.frame && w == o.w && h == o.h && path == o.path && why == o.why && content == o.content;
        }
    };
    struct MissHash {
        size_t operator()(const Miss& m) const {
            return static_cast<size_t>(m.frame * 2654435761u ^ (m.w << 16) ^ m.h ^ (m.path << 28) ^ (m.why << 24) ^ static_cast<uint32_t>(m.content));
        }
    };
    std::unordered_map<Miss, unsigned, MissHash> g_miss;
    std::string       g_missPath;
    std::atomic<int>  g_missTicks{ 0 };   // > 0: collecting, this many game ticks left
    unsigned          g_missDrawn0 = 0;

    // the folder that holds hd\: the game's, in test mode the one SHERWOODFIX_HDROOT names (ddm_hd.h HdBaseFolder)
    std::string HdRoot() { return DDM::HD::HdBaseFolder(); }

    void CloseStore(Store& st) {
        CloseData(st.dat);
        st.index.clear();
        st.tried = false;
    }

    void DropFrames() {
        ForgetReady();
        for (auto& kv : g_decoded) kv.second.checked = 0;
    }

    void OpenStore(Store& st) {
        if (st.tried) return;
        st.tried = true;
        const std::string dir = HdRoot() + "hd\\sprites\\" + st.name + "\\";
        const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE; // the upscaler may be appending
        HANDLE idx = CreateFileA((dir + "sprites.idx").c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (idx == INVALID_HANDLE_VALUE) {
            Logger::Info("HD sprites: no store '%s' (hd\\sprites\\%s\\sprites.idx).", st.name.c_str(), st.name.c_str());
            return;
        }
        struct Header { char magic[4]; uint32_t version, count, reserved; } hdr{};
        DWORD got = 0;
        bool ok = ReadFile(idx, &hdr, sizeof(hdr), &got, nullptr) && got == sizeof(hdr) &&
                  std::memcmp(hdr.magic, "HDSI", 4) == 0 && hdr.version == 1 && hdr.count > 0 && hdr.count < 4000000;
        if (ok) {
            st.index.resize(hdr.count);
            const DWORD bytes = static_cast<DWORD>(hdr.count * sizeof(IndexEntry));
            ok = ReadFile(idx, st.index.data(), bytes, &got, nullptr) && got == bytes;
        }
        CloseHandle(idx);
        if (ok) {
            ok = OpenData(st.dat, dir + "sprites.dat");
        }
        if (!ok) {
            st.index.clear();
            Logger::Warn("HD sprites: store '%s' could not be read - ignored.", st.name.c_str());
            return;
        }
        size_t present = 0;
        for (const IndexEntry& e : st.index) present += e.size != 0;
        Logger::Info("HD sprites: store '%s' holds %zu upscaled frames (of %zu in the bank).", st.name.c_str(), present, st.index.size());
    }

    // Reads one frame of a data file; false if it is not there or damaged. Raw or row spans (see
    // upscale_sprites.py).
    bool ReadEntry(const DataFile& dat, const IndexEntry& e, int wantW, int wantH, std::vector<uint16_t>& px) {
        if (!dat.open()) return false;
        if (e.size == 0 || e.w != wantW || e.h != wantH || (e.size & 1) || e.size > 64u * 1024 * 1024) return false;
        const size_t pixels = static_cast<size_t>(e.w) * e.h;
        if (e.size == pixels * 2) {
            px.resize(pixels);
            return ReadAt(dat, e.offset, px.data(), e.size);
        }
        static std::vector<uint16_t> packed;
        packed.resize(e.size / 2);
        if (!ReadAt(dat, e.offset, packed.data(), e.size)) {
            return false;
        }
        px.assign(pixels, kKey);
        size_t p = 0;
        for (int y = 0; y < e.h; ++y) {
            if (p + 2 > packed.size()) return false;
            const uint32_t first = packed[p], count = packed[p + 1];
            p += 2;
            if (first + count > e.w || p + count > packed.size()) return false;
            if (count) std::memcpy(px.data() + static_cast<size_t>(y) * e.w + first, packed.data() + p, count * 2);
            p += count;
        }
        return p == packed.size();
    }

    bool ReadFrame(Store& st, uint32_t frame, int wantW, int wantH, std::vector<uint16_t>& px) {
        OpenStore(st);
        if (!st.dat.open() || frame >= st.index.size()) return false;
        return ReadEntry(st.dat, st.index[frame], wantW, wantH, px);
    }

    // ---- run-time frames (icons)
    void OpenIcons() {
        if (g_iconsTried) return;
        g_iconsTried = true;
        const std::string dir = HdRoot() + "hd\\sprites\\_icons\\";
        const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE;
        HANDLE idx = CreateFileA((dir + "icons.idx").c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (idx == INVALID_HANDLE_VALUE) {
            Logger::Info("HD sprites: no icon store (hd\\sprites\\_icons\\icons.idx) - icons and markers are magnified as before.");
            return;
        }
        struct Header { char magic[4]; uint32_t version, count, reserved; } hdr{};
        struct Entry { uint64_t key, offset; uint32_t size; uint16_t w, h; };
        DWORD got = 0;
        std::vector<Entry> entries;
        bool ok = ReadFile(idx, &hdr, sizeof(hdr), &got, nullptr) && got == sizeof(hdr) &&
                  std::memcmp(hdr.magic, "HDIC", 4) == 0 && hdr.version == 1 && hdr.count < 1000000;
        if (ok && hdr.count) {
            entries.resize(hdr.count);
            const DWORD bytes = static_cast<DWORD>(hdr.count * sizeof(Entry));
            ok = ReadFile(idx, entries.data(), bytes, &got, nullptr) && got == bytes;
        }
        CloseHandle(idx);
        if (ok) {
            ok = OpenData(g_iconsDat, dir + "icons.dat");
        }
        if (!ok) {
            Logger::Warn("HD sprites: the icon store could not be read - ignored.");
            return;
        }
        for (const Entry& e : entries) g_icons[e.key] = IndexEntry{ e.offset, e.size, e.w, e.h };
        Logger::Info("HD sprites: icon store holds %zu upscaled run-time frames (icons, markers).", g_icons.size());
    }

    bool ReadIcon(uint64_t key, int wantW, int wantH, std::vector<uint16_t>& px) {
        OpenIcons();
        const auto it = g_icons.find(key);
        return it != g_icons.end() && ReadEntry(g_iconsDat, it->second, wantW, wantH, px);
    }

    // Length in bytes of the bank's 16-bit row RLE for `h` rows of a frame `w` wide ("u16 first,
    // u16 last, last-first+1 pixels"; last = 0xFFFF: empty row). 0 = unreadable or not such data.
    uint32_t RowDataBytes(const void* data, int w, int h) {
        __try {
            const auto* p = static_cast<const uint16_t*>(data);
            for (int y = 0; y < h; ++y) {
                const uint32_t first = p[0], last = p[1];
                p += 2;
                if (last == 0xFFFF) continue;
                if (first > last || last >= static_cast<uint32_t>(w)) return 0;
                p += last - first + 1;
            }
            return static_cast<uint32_t>(reinterpret_cast<const uint8_t*>(p) - static_cast<const uint8_t*>(data));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }

    uint64_t Fnv1a64(const uint8_t* p, size_t n, uint64_t h) {
        for (size_t i = 0; i < n; ++i) {
            h ^= p[i];
            h *= 0x100000001B3ull;
        }
        return h;
    }

    bool ReadTableEntry(void* bank, uint32_t index, BankFrame* out, uint32_t* count, uint32_t* bytes); // below

#pragma pack(push, 1)
    struct DumpRecord { uint32_t frame; uint16_t w, h; uint8_t flag, pad; uint16_t palette; uint32_t size, bytes; };
#pragma pack(pop)

    // A run-time frame that has no upscaled version yet is written, once, to
    //     hd\work\runtime_frames\play_<date>_<time>.bin
    // (the layout of the test command's dump, with count 0xFFFFFFFF = "until the end of the
    // file"). tools\hd\upscale_icons.py makes the missing frames from these files: icons of
    // missions nobody dumped by hand turn up in HD after the next run of the tool.
    std::vector<uint64_t> g_wantedSeen;
    FILE* g_wantedFile = nullptr;
    bool  g_wantedFailed = false;

    void NoteWanted(uint32_t frame, uint64_t content) {
        if (g_wantedFailed || !g_bank || DDM::HD::WorkFolder().empty() ||       // only where hd\work exists
            std::find(g_wantedSeen.begin(), g_wantedSeen.end(), content) != g_wantedSeen.end()) return;
        if (g_wantedSeen.size() >= 20000) return;
        g_wantedSeen.push_back(content);
        BankFrame e{};
        uint32_t count = 0, bytes = 0;
        if (!ReadTableEntry(g_bank, frame, &e, &count, &bytes) || bytes == 0) return;
        if (!g_wantedFile) {
            std::string dir = DDM::HD::WorkFolder();
            dir.pop_back();     // without the trailing backslash (the names below start with one)
            CreateDirectoryA((dir + "\\runtime_frames").c_str(), nullptr);
            SYSTEMTIME t{};
            GetLocalTime(&t);
            char name[64];
            std::snprintf(name, sizeof(name), "\\runtime_frames\\play_%04u%02u%02u_%02u%02u%02u.bin", t.wYear, t.wMonth, t.wDay, t.wHour, t.wMinute, t.wSecond);
            g_wantedFile = std::fopen((dir + name).c_str(), "wb");
            if (!g_wantedFile) {
                g_wantedFailed = true;
                return;
            }
            const uint32_t header[4] = { 0x52465452u, 1u, 0xFFFFFFFFu, kBankFileFrames };
            std::fwrite(header, sizeof(header), 1, g_wantedFile);
            Logger::Info("HD sprites: run-time frames without an upscaled version are collected in hd\\work%s "
                         "(tools\\hd\\upscale_icons.py makes them).", name);
        }
        DumpRecord rec{};
        rec.frame = frame;
        rec.w = e.w;
        rec.h = e.h;
        rec.flag = e.flag;
        rec.palette = e.palette;
        rec.size = e.size;
        rec.bytes = bytes;
        std::fwrite(&rec, sizeof(rec), 1, g_wantedFile);
        std::fwrite(e.data, 1, bytes, g_wantedFile);
        std::fflush(g_wantedFile);
    }

    // Content key of a run-time frame (0 = none). Called from the decoder hook: the frame's data
    // has just been read by the game, so it is there.
    uint64_t ContentKey(uint32_t frame, const BankFrame& f) {
        if (f.palette != 0xFFFF || !f.data || f.w == 0 || f.h == 0) return 0;
        uint64_t head = 0;
        std::memcpy(&head, f.data, sizeof(head)); // at least two rows' headers: always 8 bytes
        const auto it = g_runTime.find(frame);
        if (it != g_runTime.end() && it->second.data == f.data && it->second.w == f.w && it->second.h == f.h &&
            it->second.head == head) {
            return it->second.key;
        }
        RunTimeFrame r{ f.data, f.w, f.h, 0, head, 0 };
        r.bytes = RowDataBytes(f.data, f.w, f.h);
        if (r.bytes) {
            const uint16_t dims[2] = { f.w, f.h };
            r.key = Fnv1a64(static_cast<const uint8_t*>(f.data), r.bytes,
                            Fnv1a64(reinterpret_cast<const uint8_t*>(dims), sizeof(dims), 0xCBF29CE484222325ull));
            if (r.key == 0) r.key = 1;
        }
        if (g_runTime.size() > 50000) g_runTime.clear();
        g_runTime[frame] = r;
        return r.key;
    }

    uint16_t ShadowColor() {
        __try {
            void* engine = *reinterpret_cast<void**>(kAddrEngine2);
            if (!engine) return 0;
            return static_cast<uint16_t>(reinterpret_cast<uint32_t(__thiscall*)(void*, int)>(kAddrShadowColor)(engine, 0xF));
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return 0;
        }
    }

    // With 2 GB of address space (Game.exe without LARGE_ADDRESS_AWARE) half: the frames come back from the store's
    // file (the system's file cache) when needed again (docs\MEMORY_2GB.md)
    size_t CacheBudget() {
        static const size_t budget = MemoryOpt::LargeAddressAware() ? kCacheBudget : kCacheBudget / 2;
        return budget;
    }

    void EvictTo(size_t limit) {
        while (g_readyBytes > limit && !g_lru.empty()) {
            const auto it = g_ready.find(g_lru.front());
            g_lru.pop_front();
            if (it == g_ready.end()) continue;
            g_readyBytes -= it->second.px.size() * 2;
            g_ready.erase(it);
        }
    }

    void Evict(size_t needed) {
        EvictTo(CacheBudget() > needed ? CacheBudget() - needed : 0);
    }

    // MemoryOpt's relief (main thread only - the frames are drawn there; called from the game's surface creation or a
    // level change, never while a frame is drawn): every ready frame goes and its heap with them - freed blocks inside a
    // heap would not give the address space back. They are read again from the stores as they are drawn.
    size_t ReliefCache(int) {
        if (!Diag::IsMainThread()) return 0;
        const size_t before = g_readyBytes;
        g_ready.clear();
        g_lru.clear();
        g_readyBytes = 0;
        if (g_cacheHeap) {
            HeapDestroy(g_cacheHeap);
            g_cacheHeap = nullptr;
        }
        std::vector<uint16_t>().swap(g_readScratch);
        return before;
    }

    // The HD frame as it has to be drawn: marker pixels replaced by the shadow colour where the
    // game's decoder does that too. nullptr = not available.
    // Night and fog levels. The game mixes every decoded pixel with a colour (0x005046E0, called
    // with tone 1: 50 % and RGB(0,30,60); tone 2: 60 % and white):
    //     channel = channel * percent / 100 + colour channel * (100 - percent) / 100
    // green is treated as 5 bits; the colour key and the shadow colour are left alone.
    void TintFrame(std::vector<uint16_t>& px, uint32_t tone, uint16_t shadowColor, bool hasShadowColor) {
        const int percent = tone == 1 ? 50 : 60;
        const uint32_t colour = tone == 1 ? 0x00E7u : 0xFFFFu; // 0x005EF320(0, 0x1E, 0x3C) -> 0x00E7
        const int keep = 100 - percent;
        const int rAdd = static_cast<int>((colour >> 11) * keep) / 100;
        const int gAdd = static_cast<int>(((colour >> 5) & 0x3E) * keep) / 100;
        const int bAdd = static_cast<int>((colour & 0x1F) * keep) / 100;
        for (uint16_t& p : px) {
            if (p == kKey || p == kMarker || (hasShadowColor && p == shadowColor)) continue;
            const int g = static_cast<int>(((p >> 5) & 0x3E) * percent) / 100 + gAdd;
            const int r = static_cast<int>((p >> 11) * percent) / 100 + rAdd;
            const int b = static_cast<int>((p & 0x1F) * percent) / 100 + bAdd;
            uint16_t out = static_cast<uint16_t>(((r << 11) & 0xF800) | ((g << 5) & 0x07C0) | (b & 0x1F));
            if (out == kKey || out == kMarker) out = static_cast<uint16_t>(out + 1); // must stay a real colour
            p = out;
        }
    }

    const Ready* GetReady(const Decoded& rec, uint16_t shadowColor) {
        const uint64_t state = (static_cast<uint64_t>(rec.flag ? shadowColor : 0xFFFFu) << 32) |
                               (static_cast<uint64_t>(rec.flag) << 48) | (static_cast<uint64_t>(rec.tone & 3) << 49);
        const bool runTime = rec.frame >= kBankFileFrames;
        if (runTime && rec.content == 0) return nullptr;
        // a run-time frame goes by its content (a 64-bit hash mixed with the state; the top bit
        // keeps these keys apart from those of the bank's frames, which fit in 51 bits)
        const uint64_t key = runTime ? ((rec.content * 0x9E3779B97F4A7C15ull) ^ state) | (1ull << 63) : (rec.frame | state);
        auto it = g_ready.find(key);
        if (it != g_ready.end()) return Touch(it->second);
        if (g_readyMissing.count(key)) return nullptr;
        Ready r;
        r.w = rec.fw * 2;
        r.h = rec.fh * 2;
        std::vector<uint16_t>& px = g_readScratch;
        const bool found = runTime ? ReadIcon(rec.content, r.w, r.h, px)
                                   : (ReadFrame(g_stores[0], rec.frame, r.w, r.h, px) || ReadFrame(g_stores[1], rec.frame, r.w, r.h, px));
        if (!found) {
            if (runTime) NoteWanted(rec.frame, rec.content);
            NoteMissing(key);
            return nullptr;
        }
        Evict(px.size() * 2);
        if (rec.flag) {
            // what 0x005E3919 does at low resolution: marker -> shadow colour, and a real pixel
            // that happens to have that colour is nudged away from it
            for (uint16_t& p : px) {
                if (p == kMarker) p = shadowColor;
                else if (p == shadowColor && p != kKey) p = static_cast<uint16_t>(p + 1);
            }
        }
        if (rec.tone == 1 || rec.tone == 2) {
            TintFrame(px, rec.tone, shadowColor, rec.flag != 0);
        }
        try {
            r.px.assign(px.begin(), px.end());
        } catch (...) {                     // (no room in the address space: drawn as the game draws it)
            NoRoom();
            return nullptr;
        }
        return AddReady(key, std::move(r));
    }

    // One store of in-between frames: its sorted index and data, and - for exactly this index - its quality
    // list and step lengths. `label` names it in the log.
    void OpenBetweenStore(const char* folder, const char* label, std::vector<BetweenEntry>& entries, DataFile& dat,
                          std::vector<uint8_t>& quality, std::vector<uint8_t>& hold) {
        const std::string dir = HdRoot() + "hd\\sprites\\" + folder + "\\";
        const DWORD share = FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE; // the generator may be appending
        HANDLE idx = CreateFileA((dir + "between.idx").c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (idx == INVALID_HANDLE_VALUE) {
            Logger::Info("HD sprites: no in-between frames for %s (hd\\sprites\\%s\\between.idx).", label, folder);
            return;
        }
        struct Header { char magic[4]; uint32_t version, count, reserved; } hdr{};
        DWORD got = 0;
        bool ok = ReadFile(idx, &hdr, sizeof(hdr), &got, nullptr) && got == sizeof(hdr) &&
                  std::memcmp(hdr.magic, "HDBT", 4) == 0 && hdr.version == 1 && hdr.count < 4000000;
        if (ok && hdr.count) {
            entries.resize(hdr.count);
            const DWORD bytes = static_cast<DWORD>(hdr.count * sizeof(BetweenEntry));
            ok = ReadFile(idx, entries.data(), bytes, &got, nullptr) && got == bytes;
        }
        CloseHandle(idx);
        if (ok) {
            // the lookup is a binary search: the order must be right
            ok = std::is_sorted(entries.begin(), entries.end(), [](const BetweenEntry& x, const BetweenEntry& y) {
                return x.a != y.a ? x.a < y.a : x.b < y.b;
            });
        }
        if (ok) {
            ok = OpenData(dat, dir + "between.dat");
        }
        if (!ok) {
            entries.clear();
            Logger::Warn("HD sprites: the in-between frame store of %s could not be read - ignored.", label);
            return;
        }
        size_t usable = 0;
        for (const BetweenEntry& e : entries) usable += e.size != 0;
        Logger::Info("HD sprites: %zu in-between frames for %s available (%zu frame pairs known).", usable, label, entries.size());

        // their quality (see g_betweenQ): only for exactly this index. between.q belongs to the store of the
        // current HD pack, between.v1.q to the first one (soft frames by mixing, 2026-11-14): the mod archive
        // carries both, the one whose CRC matches the installed index is taken.
        quality.clear();
        struct QHeader { char magic[4]; uint32_t version, count, crc; } qh{};
        uint32_t crc = Crc32(0, reinterpret_cast<const uint8_t*>(&hdr), sizeof(hdr));
        crc = Crc32(crc, reinterpret_cast<const uint8_t*>(entries.data()), entries.size() * sizeof(BetweenEntry));

        // the steps' lengths (see g_betweenHold), for exactly this index as well
        hold.clear();
        HANDLE tf = CreateFileA((dir + "between.t").c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (tf != INVALID_HANDLE_VALUE) {
            QHeader th{};
            bool tok = ReadFile(tf, &th, sizeof(th), &got, nullptr) && got == sizeof(th) && std::memcmp(th.magic, "HDBS", 4) == 0 &&
                       th.version == 1 && th.count == entries.size() && th.crc == crc;
            if (tok) {
                hold.resize(static_cast<size_t>(th.count) * 2);
                const DWORD bytes = static_cast<DWORD>(hold.size());
                tok = ReadFile(tf, hold.data(), bytes, &got, nullptr) && got == bytes;
            }
            CloseHandle(tf);
            if (!tok) hold.clear();
            size_t known = 0;
            for (uint8_t t : hold) known += t != 0;
            if (tok) Logger::Info("HD sprites: step lengths of %s (between.t) known for %zu of %zu changes.", label, known, hold.size());
            else Logger::Warn("HD sprites: between.t of %s does not belong to its store - step lengths measured while playing.", label);
        }
        const char* used = nullptr;
        bool any = false;
        for (const char* name : { "between.q", "between.v1.q" }) {
            HANDLE qf = CreateFileA((dir + name).c_str(), GENERIC_READ, share, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
            if (qf == INVALID_HANDLE_VALUE) continue;
            any = true;
            bool qok = ReadFile(qf, &qh, sizeof(qh), &got, nullptr) && got == sizeof(qh) && std::memcmp(qh.magic, "HDBQ", 4) == 0 &&
                       qh.version == 1 && qh.count == entries.size() && qh.crc == crc;
            if (qok) {
                quality.resize(qh.count);
                qok = ReadFile(qf, quality.data(), qh.count, &got, nullptr) && got == qh.count;
            }
            CloseHandle(qf);
            if (qok) {
                used = name;
                break;
            }
            quality.clear();
        }
        if (!any) {
            Logger::Info("HD sprites: no quality list for %s (hd\\sprites\\%s\\between.q) - all are used.", label, folder);
            return;
        }
        if (!used) {
            Logger::Warn("HD sprites: no between.q belongs to the in-between store of %s - all frames are used.", label);
            return;
        }
        const int limit = SherwoodConfig::Get().hdInBetweenQuality;
        size_t kept = 0;
        for (size_t i = 0; i < entries.size(); ++i) kept += entries[i].size != 0 && quality[i] <= limit;
        Logger::Info("HD sprites: %s - quality list %s, frames up to a difference of %d of 255 (HDInBetweenQuality): %zu of %zu used.",
                     label, used, limit, kept, usable);
    }

    void OpenBetween() {
        if (g_betweenTried) return;
        g_betweenTried = true;
        OpenBetweenStore("_between", "the characters", g_between, g_betweenDat, g_betweenQ, g_betweenHold);
        OpenBetweenStore("_between_more", "the characters (second try)", g_betweenMore, g_betweenMoreDat, g_betweenMoreQ, g_betweenMoreHold);
        OpenBetweenStore("_between_anim", "the level's animations", g_betweenAnim, g_betweenAnimDat, g_betweenAnimQ, g_betweenAnimHold);
    }

    // The entry of the pair (prev, cur) in a store (either order; any entry, also one the generator rejected), or -1.
    ptrdiff_t PairIn(const std::vector<BetweenEntry>& entries, uint32_t prev, uint32_t cur) {
        if (entries.empty()) return -1;
        const uint32_t a = (std::min)(prev, cur), b = (std::max)(prev, cur);
        const auto it = std::lower_bound(entries.begin(), entries.end(), std::make_pair(a, b),
                                         [](const BetweenEntry& e, const std::pair<uint32_t, uint32_t>& k) {
                                             return e.a != k.first ? e.a < k.first : e.b < k.second;
                                         });
        if (it == entries.end() || it->a != a || it->b != b) return -1;
        return static_cast<ptrdiff_t>(it - entries.begin());
    }

    // How many ticks `cur` stays when the animation goes prev -> cur (0 = unknown), from a store's between.t.
    int HoldIn(const std::vector<BetweenEntry>& entries, const std::vector<uint8_t>& hold, size_t index, uint32_t cur) {
        if (hold.empty()) return 0;
        return hold[cur == entries[index].b ? index : entries.size() + index];
    }

    ptrdiff_t FindBetween(uint32_t prev, uint32_t cur, float elapsed, int heldPrev) {
        OpenBetween();
        // the first store with a frame for the pair (a pair the characters' store rejected may have one from the
        // second try)
        size_t base = 0;
        int set = -1;
        ptrdiff_t found = -1;
        for (int i = 0; i < kBetweenSets; ++i) {
            const BetweenSet b = SetOf(i);
            const ptrdiff_t at = PairIn(b.entries, prev, cur);
            if (at >= 0 && b.entries[static_cast<size_t>(at)].size != 0) {
                set = i;
                found = at;
                break;
            }
            base += b.entries.size();
        }
        if (set < 0) return -1;
        const BetweenSet b = SetOf(set);
        const size_t index = static_cast<size_t>(found);
        if (!b.quality.empty() && b.quality[index] > SherwoodConfig::Get().hdInBetweenQuality) {
            return -1;              // too soft, or no motion to show: the animation as the game shows it
        }
        int ticks = HoldIn(b.entries, b.hold, index, cur);
        if (ticks <= 0) ticks = heldPrev;
        // At most 4 ticks: a pose the game holds longer still changes within 80 ms, not in slow motion.
        ticks = (std::max)(1, (std::min)(ticks, 4));
        // 1 tick: up to 0.45 (measured at 144 Hz: centres the switch, see kBetweenPhase), 2: 0.95, 3: 1.45, 4: 1.95
        if (elapsed >= 0.5f * static_cast<float>(ticks) - (0.5f - kBetweenPhase)) return -1;
        return static_cast<ptrdiff_t>(base + index);
    }

    const Ready* GetBetween(size_t index, uint32_t cur, uint32_t tone, int* dx, int* dy) {
        size_t local = index;
        int set = 0;
        while (set < kBetweenSets - 1 && local >= SetOf(set).entries.size()) {
            local -= SetOf(set).entries.size();
            ++set;
        }
        const BetweenSet b = SetOf(set);
        if (local >= b.entries.size()) return nullptr;
        const std::vector<BetweenEntry>& entries = b.entries;
        const DataFile& dat = b.dat;
        const auto it = entries.begin() + static_cast<ptrdiff_t>(local);
        *dx = cur == it->a ? it->dxA : it->dxB;
        *dy = cur == it->a ? it->dyA : it->dyB;
        const uint64_t key = (1ull << 62) | (static_cast<uint64_t>(tone & 3) << 40) | static_cast<uint64_t>(index);
        auto hit = g_ready.find(key);
        if (hit != g_ready.end()) return Touch(hit->second);
        if (g_readyMissing.count(key)) return nullptr;
        Ready r;
        r.w = it->w;
        r.h = it->h;
        std::vector<uint16_t>& px = g_readScratch;
        if (!ReadEntry(dat, IndexEntry{ it->offset, it->size, it->w, it->h }, r.w, r.h, px)) {
            NoteMissing(key);
            return nullptr;
        }
        Evict(px.size() * 2);
        if (tone == 1 || tone == 2) TintFrame(px, tone, 0, false);
        try {
            r.px.assign(px.begin(), px.end());
        } catch (...) {
            NoRoom();
            return nullptr;
        }
        return AddReady(key, std::move(r));
    }

    // Which frame did this sprite object show before it changed to `frame`, how many ticks ago was that,
    // and how long did that frame stay? The game decodes the frame of every visible sprite in every tick.
    void TrackSprite(void* sprite, uint32_t frame, Decoded& rec) {
        if (g_anim.size() > 20000) g_anim.clear();
        SpriteAnim& a = g_anim[sprite];
        if (a.tick != g_tick) {
            if (a.tick + 1 != g_tick) {             // not followed through the last tick: from here on
                a.prev = a.cur = frame;
                a.since = g_tick;
                a.held = 0;
            } else if (frame != a.cur) {            // the animation stepped
                a.held = g_tick - a.since;
                a.prev = a.cur;
                a.cur = frame;
                a.since = g_tick;
            }
            a.tick = g_tick;
        } else if (a.cur != frame) {
            a.cur = a.prev = frame;                 // two frames inside one tick: not an animation step that can be followed
            a.since = g_tick;
            a.held = 0;
        }
        rec.prev = a.prev;
        rec.age = static_cast<uint8_t>((std::min)(g_tick - a.since, 255u));
        rec.heldPrev = static_cast<uint8_t>((std::min)(a.held, 255u));
    }

    uint32_t __fastcall Hook_SpriteDecode(void* sprite, void* edx, void* arg) {
        g_spriteNow = sprite;
        const uint32_t r = o_SpriteDecode(sprite, edx, arg);
        g_spriteNow = nullptr;
        return r;
    }

    // Does the surface still hold the frame the decoder put there? Compared by transparency at a
    // grid of points: an overdrawn surface, or another frame, does not agree. A surface the game
    // cut occluded parts out of may be transparent where the frame is solid, but not the reverse.
    bool SurfaceMatches(const Buf& src, const Decoded& rec, const Ready& hd, double* colourDiff) {
        int tested = 0, hidden = 0, extra = 0;
        uint32_t diffSum = 0, diffCount = 0;
        const int stepX = (std::max)(1, rec.fw / 12), stepY = (std::max)(1, rec.fh / 12);
        for (int y = stepY / 2; y < rec.fh && y < src.h; y += stepY) {
            const auto* row = reinterpret_cast<const uint16_t*>(src.bits + static_cast<size_t>(y) * src.pitch);
            const uint16_t* h0 = hd.px.data() + static_cast<size_t>(2 * y) * hd.w;
            const uint16_t* h1 = h0 + hd.w;
            for (int x = stepX / 2; x < rec.fw && x < src.w; x += stepX) {
                const uint16_t low = row[x];
                const uint16_t q[4] = { h0[2 * x], h0[2 * x + 1], h1[2 * x], h1[2 * x + 1] };
                const bool lowClear = low == kKey;
                int hdClear = 0, solid = 0, r = 0, g = 0, b = 0;
                for (const uint16_t p : q) {
                    if (p == kKey) { ++hdClear; continue; }
                    if (p == kMarker) continue;
                    ++solid;
                    r += p >> 11; g += (p >> 5) & 0x3F; b += p & 0x1F;
                }
                ++tested;
                if (lowClear && hdClear == 0) ++hidden;
                if (!lowClear && hdClear == 4) ++extra;
                if (!lowClear && solid == 4) {
                    // same colours? (night/fog tint, recoloured palettes ... must agree with what the game decoded)
                    diffSum += static_cast<uint32_t>(std::abs((low >> 11) * 4 - r)) * 2 +       // 5 bits -> 8 bits, mean of 4
                               static_cast<uint32_t>(std::abs(((low >> 5) & 0x3F) * 4 - g)) +
                               static_cast<uint32_t>(std::abs((low & 0x1F) * 4 - b)) * 2;
                    ++diffCount;
                }
            }
        }
        const double diff = diffCount ? static_cast<double>(diffSum) / (3.0 * diffCount) : 0.0; // per channel, of 255
        if (colourDiff) *colourDiff = diff;
        // up to 1 in 8 may disagree in shape (thin outlines move by half a pixel)
        if (tested == 0 || extra * 8 > tested) return false;
        if (diffCount >= 6 && diff > kMaxColourDiff) return false;
        return rec.masked || hidden * 8 <= tested;
    }

    // The record of the surface whose pixels start at `bits`, checked against the HD frame.
    const Ready* Lookup(const Buf& src, const Decoded** recOut) {
        if (g_variant == "off" || !SherwoodConfig::Get().hdSprites) return nullptr;
        auto it = g_decoded.find(src.bits);
        if (it == g_decoded.end()) return nullptr;
        Decoded& rec = it->second;
        if (rec.checked < 0 || rec.tone > 2 || rec.w != src.w || rec.h != src.h || rec.fw > src.w || rec.fh > src.h) return nullptr;
        const uint16_t shadow = rec.flag ? ShadowColor() : 0;
        const Ready* hd = GetReady(rec, shadow);
        if (!hd) return nullptr;
        if (rec.checked == 0) {
            double colourDiff = 0.0;
            rec.checked = SurfaceMatches(src, rec, *hd, &colourDiff) ? 1 : -1;
            if (colourDiff > g_worstColourDiff && rec.checked > 0) g_worstColourDiff = colourDiff;
            if (rec.checked > 0 && colourDiff > 24.0) {
                // accepted, but not by much: worth a look at the upscaled frame (once per frame, a few lines per session)
                static std::vector<uint32_t> s_close;
                if (s_close.size() < 25 && std::find(s_close.begin(), s_close.end(), rec.frame) == s_close.end()) {
                    s_close.push_back(rec.frame);
                    Logger::Info("HD sprites: frame %u (%ux%u, cut=%d, tone=%u) accepted with a large colour difference: %.1f of 255 (limit %.0f).",
                                 rec.frame, rec.fw, rec.fh, rec.masked ? 1 : 0, rec.tone, colourDiff, kMaxColourDiff);
                }
            }
            if (rec.checked < 0) {
                static std::vector<uint32_t> s_logged;
                if (s_logged.size() < 40 && std::find(s_logged.begin(), s_logged.end(), rec.frame) == s_logged.end()) {
                    s_logged.push_back(rec.frame);
                    Logger::Info("HD sprites: frame %u (%ux%u in a %dx%d surface, cut=%d, tone=%u) does not look like its upscaled version "
                                 "(colours differ by %.1f of 255); drawn the old way.",
                                 rec.frame, rec.fw, rec.fh, src.w, src.h, rec.masked ? 1 : 0, rec.tone, colourDiff);
                }
                return nullptr;
            }
        }
        if (recOut) *recOut = &rec;
        return hd;
    }

    void MarkCut(const LockInfo* lock) {
        __try {
            if (!lock || !lock->bits) return;
            auto it = g_decoded.find(lock->bits);
            if (it != g_decoded.end()) {
                it->second.masked = true;
                it->second.checked = 0;
            }
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }

    uint32_t __fastcall Hook_CutA(void* sprite, void* edx, void* a, LockInfo* lock, void* pos) {
        const uint32_t r = o_CutA(sprite, edx, a, lock, pos);
        MarkCut(lock);
        return r;
    }

    uint32_t __fastcall Hook_CutB(void* sprite, void* edx, void* a, LockInfo* lock, void* pos, uint32_t b) {
        const uint32_t r = o_CutB(sprite, edx, a, lock, pos, b);
        MarkCut(lock);
        return r;
    }

    void Remember(const LockInfo* lock, void* bank, uint32_t frame, uint32_t tone) {
        __try {
            if (!lock || !lock->bits || lock->bpp != 16) return;
            const auto* table = *reinterpret_cast<const BankFrame* const*>(static_cast<const uint8_t*>(bank) + 0xC);
            if (!table) return;
            const BankFrame& f = table[frame];
            Decoded rec;
            rec.frame = frame;
            rec.tone = tone;
            rec.w = lock->w;
            rec.h = lock->h;
            rec.fw = f.w;
            rec.fh = f.h;
            rec.lossless = f.palette == 0xFFFF;
            rec.flag = rec.lossless ? f.flag : 0;
            if (frame >= kBankFileFrames) rec.content = ContentKey(frame, f);
            rec.prev = frame;
            if (g_spriteNow && frame < kBankFileFrames) TrackSprite(g_spriteNow, frame, rec);
            rec.sprite = g_spriteNow;
            g_bank = bank;
            if (g_decoded.size() > 20000) g_decoded.clear();
            g_decoded[lock->bits] = rec;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }

    void Forget(const LockInfo* lock) {
        __try {
            if (lock && lock->bits) g_decoded.erase(lock->bits);
        } __except (EXCEPTION_EXECUTE_HANDLER) {
        }
    }

    int __fastcall Hook_Decode(void* bank, void* edx, LockInfo* lock, uint32_t frame, uint32_t tone) {
        const int r = o_Decode(bank, edx, lock, frame, tone);
        Remember(lock, bank, frame, tone);
        return r;
    }

    // decoded through a mask: the surface holds only part of the frame
    int __fastcall Hook_DecodeMaskedA(void* bank, void* edx, LockInfo* lock, uint32_t frame, uint32_t a) {
        const int r = o_DecodeMaskedA(bank, edx, lock, frame, a);
        Forget(lock);
        return r;
    }

    int __fastcall Hook_DecodeMaskedB(void* bank, void* edx, LockInfo* lock, uint32_t frame, uint32_t a, uint32_t b) {
        const int r = o_DecodeMaskedB(bank, edx, lock, frame, a, b);
        Forget(lock);
        return r;
    }

    bool Hook(uintptr_t addr, const uint8_t* prolog, size_t n, void* detour, void** original) {
        return std::memcmp(reinterpret_cast<const void*>(addr), prolog, n) == 0 &&
               MH_CreateHook(reinterpret_cast<LPVOID>(addr), detour, original) == MH_OK &&
               MH_EnableHook(reinterpret_cast<LPVOID>(addr)) == MH_OK;
    }

    inline uint16_t Darken565(uint32_t px, int32_t mul, const uint16_t* m) {
        const uint32_t b = static_cast<uint32_t>((static_cast<int32_t>((px & 0x1F) << 10) * mul) >> 16) & m[0];
        const uint32_t g = static_cast<uint32_t>((static_cast<int32_t>(((px >> 5) & 0x3F) << 9) * mul) >> 16) & m[1];
        const uint32_t r = static_cast<uint32_t>((static_cast<int32_t>((px >> 11) << 10) * mul) >> 16) & m[2];
        return static_cast<uint16_t>(((b >> 8) & 0xFF) | (g >> 2) | (r << 3));
    }

    // What the game cut out of a sprite surface because walls, trees ... hide it, as a map over
    // the frame's low-resolution pixels: 2 = hidden, 1 = visible. Known where the upscaled frame
    // is solid (there a colour-key pixel in the surface can only be a cut); spread from there to
    // the pixels around, because the in-between frame covers a slightly different area than the
    // frame the game decoded. Returns false if nothing is hidden.
    bool HiddenMap(const Buf& sb, const Decoded& rec, const Ready& hd, std::vector<uint8_t>& state) {
        const int fw = rec.fw, fh = rec.fh;
        state.assign(static_cast<size_t>(fw) * fh, 0);
        bool any = false;
        for (int y = 0; y < fh; ++y) {
            const auto* low = reinterpret_cast<const uint16_t*>(sb.bits + static_cast<size_t>(y) * sb.pitch);
            const uint16_t* h0 = hd.px.data() + static_cast<size_t>(2 * y) * hd.w;
            const uint16_t* h1 = h0 + hd.w;
            uint8_t* s = state.data() + static_cast<size_t>(y) * fw;
            for (int x = 0; x < fw; ++x) {
                if (h0[2 * x] == kKey || h0[2 * x + 1] == kKey || h1[2 * x] == kKey || h1[2 * x + 1] == kKey) continue;
                s[x] = low[x] == kKey ? 2 : 1;
                any |= s[x] == 2;
            }
        }
        if (!any) return false;
        static std::vector<uint8_t> next;
        for (int round = 0; round < 6; ++round) {
            next = state;
            for (int y = 0; y < fh; ++y) {
                for (int x = 0; x < fw; ++x) {
                    const size_t i = static_cast<size_t>(y) * fw + x;
                    if (state[i]) continue;
                    uint8_t v = 0;
                    if (x > 0 && state[i - 1]) v = (std::max)(v, state[i - 1]);
                    if (x + 1 < fw && state[i + 1]) v = (std::max)(v, state[i + 1]);
                    if (y > 0 && state[i - fw]) v = (std::max)(v, state[i - fw]);
                    if (y + 1 < fh && state[i + fw]) v = (std::max)(v, state[i + fw]);
                    next[i] = v;
                }
            }
            state.swap(next);
        }
        return true;
    }

    // An in-between frame, whole, with its top-left corner at (x0, y0) of the destination.
    // `hidden` (may be nullptr): HiddenMap of the frame the game decoded, fw x fh; the in-between
    // frame's pixel (x, y) lies over pixel ((x + ox) / 2, (y + oy) / 2) of that frame.
    void DrawBetween(const Ready& mid, const Buf& db, int x0, int y0, uint32_t factor,
                     const uint8_t* hidden, int fw, int fh, int ox, int oy) {
        const auto* mask = reinterpret_cast<const uint16_t*>(kAddrSpanMask);
        const int32_t mul = static_cast<int16_t>(static_cast<uint16_t>(factor << 6));
        const int xa = (std::max)(0, -x0), xb = (std::min)(mid.w, db.w - x0);
        for (int y = (std::max)(0, -y0); y < mid.h && y0 + y < db.h; ++y) {
            const uint16_t* row = mid.px.data() + static_cast<size_t>(y) * mid.w;
            auto* out = reinterpret_cast<uint16_t*>(db.bits + static_cast<size_t>(y0 + y) * db.pitch) + x0;
            const uint8_t* hrow = hidden ? hidden + static_cast<size_t>((std::min)((std::max)((y + oy) >> 1, 0), fh - 1)) * fw : nullptr;
            for (int x = xa; x < xb; ++x) {
                const uint32_t p = row[x];
                if (p == kKey) continue;
                if (hrow && hrow[(std::min)((std::max)((x + ox) >> 1, 0), fw - 1)] == 2) continue; // behind a wall, a tree ...
                out[x] = p == kMarker ? Darken565(out[x], mul, mask) : static_cast<uint16_t>(p);
            }
        }
    }

    // The same for a frame drawn by a DirectDraw stretch (TryStretch): the colour key is left out, a shadow
    // pixel gets `shadow` - the solid colour the game decoded the frame's shadow with (0 = left out).
    void DrawBetweenKeyed(const Ready& mid, const Buf& db, int x0, int y0, const uint8_t* hidden, int fw, int fh,
                          int ox, int oy, uint32_t shadow) {
        const int xa = (std::max)(0, -x0), xb = (std::min)(mid.w, db.w - x0);
        for (int y = (std::max)(0, -y0); y < mid.h && y0 + y < db.h; ++y) {
            const uint16_t* row = mid.px.data() + static_cast<size_t>(y) * mid.w;
            auto* out = reinterpret_cast<uint16_t*>(db.bits + static_cast<size_t>(y0 + y) * db.pitch) + x0;
            const uint8_t* hrow = hidden ? hidden + static_cast<size_t>((std::min)((std::max)((y + oy) >> 1, 0), fh - 1)) * fw : nullptr;
            for (int x = xa; x < xb; ++x) {
                uint32_t p = row[x];
                if (p == kKey) continue;
                if (hrow && hrow[(std::min)((std::max)((x + ox) >> 1, 0), fw - 1)] == 2) continue; // behind a wall, a tree ...
                if (p == kMarker) {
                    if (!shadow) continue;
                    p = shadow;
                }
                out[x] = static_cast<uint16_t>(p);
            }
        }
    }

    // Where the figure is in the frame: the centre of its opaque pixels (HD pixels; the frame's own size when it
    // has none). Kept with the frame.
    void FigureCentre(const Ready& f, int& x, int& y) {
        if (f.figX < 0) {
            int64_t sx = 0, sy = 0, n = 0;
            for (int yy = 0; yy < f.h; ++yy) {
                const uint16_t* row = f.px.data() + static_cast<size_t>(yy) * f.w;
                for (int xx = 0; xx < f.w; ++xx) {
                    if (row[xx] == kKey || row[xx] == kMarker) continue;
                    sx += xx;
                    sy += yy;
                    ++n;
                }
            }
            f.figX = n ? static_cast<int>(sx / n) : f.w / 2;
            f.figY = n ? static_cast<int>(sy / n) : f.h / 2;
        }
        x = f.figX;
        y = f.figY;
    }

    // The colour the game gave the frame's shadow in the surface (0 = none seen).
    uint32_t ShadowColourOf(const Buf& sb, const Ready& hd) {
        for (int hy = 0; hy < hd.h; hy += 2) {
            const uint16_t* row = hd.px.data() + static_cast<size_t>(hy) * hd.w;
            const auto* low = reinterpret_cast<const uint16_t*>(sb.bits + static_cast<size_t>(hy >> 1) * sb.pitch);
            for (int hx = 0; hx < hd.w; hx += 2) {
                if (row[hx] == kMarker && low[hx >> 1] != kKey) return low[hx >> 1];
            }
        }
        return 0;
    }

    // A level animation's sprite drawn by TryStretch - its step is one of the level animations' store
    // (_between_anim). The figure glides from where the previous frame lay to its own place during the step
    // (a step late; nobody controls these animations), and in the first half of the step its in-between frame
    // is shown, if there is one. offX / offY: destination pixel (X, Y) shows HD pixel (X + offX, Y + offY) -
    // moved here by the glide; `glided` = it was moved. Returns true when the in-between frame was drawn.
    constexpr int kGlideMin = 4;     // HD pixels the figure must move in a step to glide
    constexpr int kGlideMax = 80;    // ... and may move at most (a pigeon's flight ~10-30; the loop starting over
                                     // jumps far)
    bool AnimateLevelSprite(const Buf& dst, const Buf& src, const Decoded& rec, const Ready& hd, int& offX, int& offY,
                            bool& glided) {
        glided = false;
        if (!rec.sprite || rec.fw > src.w || rec.fh > src.h || hd.w != rec.fw * 2 || hd.h != rec.fh * 2) return false;
        int originX = 0, originY = 0;
        if (!HD::LevelOrigin(originX, originY)) return false;
        // where the figure is in the level (HD px): the frame's top-left corner + the centre of its opaque pixels.
        // Not the corner alone: the frames of a bird sitting in one place are cut to different sizes, the game
        // places each so the bird stays - gliding the corners made it wobble.
        int figX = 0, figY = 0;
        FigureCentre(hd, figX, figY);
        const int lx = originX - offX + figX, ly = originY - offY + figY;
        if (g_places.size() > 20000) g_places.clear();
        SpritePlace& pl = g_places[rec.sprite];
        if (pl.tick + 2 < g_tick || pl.tick > g_tick) {          // not followed lately: from here on
            pl = SpritePlace{};
            pl.cur = pl.prev = rec.frame;
            pl.px = lx;
            pl.py = ly;
        } else if (rec.frame != pl.cur) {
            pl.prev = pl.cur;
            pl.px = pl.cx;
            pl.py = pl.cy;
            pl.cur = rec.frame;
        }
        pl.cx = lx;
        pl.cy = ly;
        pl.tick = g_tick;
        if (rec.prev == rec.frame || pl.prev != rec.prev) return false;     // no step to follow
        OpenBetween();
        const ptrdiff_t pair = PairIn(g_betweenAnim, rec.prev, rec.frame);
        if (pair < 0) return false;                                        // not a level animation's step
        const float phase = Timing::RenderPhase();
        if (phase < 0.0f) return false;
        const float elapsed = static_cast<float>(rec.age) + phase;
        int ticks = HoldIn(g_betweenAnim, g_betweenAnimHold, static_cast<size_t>(pair), rec.frame);
        if (ticks <= 0) ticks = rec.heldPrev;
        ticks = (std::max)(1, (std::min)(ticks, 4));
        const float t = (std::min)(1.0f, elapsed / static_cast<float>(ticks));
        const int jx = lx - pl.px, jy = ly - pl.py;                        // the figure's jump from the previous frame
        // a real move (a flight, a swim) - not the few pixels a pose change moves the figure's centre; only with
        // the smooth movement of the objects on (SmoothMotion=1): with it off nothing glides between ticks
        const int jump = (std::max)(std::abs(jx), std::abs(jy));
        const bool glide = jump >= kGlideMin && jump <= kGlideMax && t < 1.0f && MotionSmooth::IsEnabled();
        if (g_betweenOn.load(std::memory_order_relaxed) && rec.age < 4) {
            const ptrdiff_t entry = FindBetween(rec.prev, rec.frame, elapsed, rec.heldPrev);
            if (entry >= 0) {
                int mx = 0, my = 0;
                if (const Ready* mid = GetBetween(static_cast<size_t>(entry), rec.frame, rec.tone, &mx, &my)) {
                    // the in-between frame lies half-way between the two; gliding, it is where the figure is now
                    const float back = glide ? 0.5f - t : 0.0f;
                    const int x0 = -offX + mx + static_cast<int>(std::lround(-static_cast<float>(jx) * back));
                    const int y0 = -offY + my + static_cast<int>(std::lround(-static_cast<float>(jy) * back));
                    static std::vector<uint8_t> hidden;
                    const bool cutNow = rec.masked && HiddenMap(src, rec, hd, hidden);
                    DrawBetweenKeyed(*mid, dst, x0, y0, cutNow ? hidden.data() : nullptr, rec.fw, rec.fh, mx, my, ShadowColourOf(src, hd));
                    if (TraceActive()) {
                        char text[140];
                        std::snprintf(text, sizeof(text), "ABT %u->%u at=(%d,%d) size=%dx%d jump=(%d,%d) t=%.2f", rec.prev, rec.frame,
                                      x0, y0, mid->w, mid->h, jx, jy, t);
                        TraceMark(text);
                    }
                    g_betweenDrawn.fetch_add(1, std::memory_order_relaxed);
                    g_drawn.fetch_add(1, std::memory_order_relaxed);
                    return true;
                }
            }
        }
        if (glide) {
            offX += static_cast<int>(std::lround(static_cast<float>(jx) * (1.0f - t)));
            offY += static_cast<int>(std::lround(static_cast<float>(jy) * (1.0f - t)));
            glided = true;
            if (TraceActive()) {
                char text[120];
                std::snprintf(text, sizeof(text), "AGL %u->%u jump=(%d,%d) t=%.2f", rec.prev, rec.frame, jx, jy, t);
                TraceMark(text);
            }
        }
        return false;
    }
}

void InstallHooks() {
    // also with HDSprites=0 at the start: the settings panel can switch them on (the look-ups check it each time)
    if (!SherwoodConfig::Get().hdBackgrounds) return;
    static const uint8_t kDecode[]  = { 0x53, 0x55, 0x56, 0x57, 0x8B, 0x7C, 0x24, 0x18, 0x8B, 0xF1, 0x57, 0xE8 };
    static const uint8_t kMaskedA[] = { 0x83, 0xEC, 0x08, 0x56, 0x57, 0x8B, 0x7C, 0x24, 0x18, 0x8B, 0xF1, 0x57, 0xE8 };
    static const uint8_t kMaskedB[] = { 0x83, 0xEC, 0x08, 0x53, 0x8B, 0x5C, 0x24, 0x14, 0x55, 0x56, 0x57, 0x8B, 0xF1, 0x53, 0xE8 };
    // all three or none: a surface filled by an unhooked decoder would keep a stale record
    const bool known = std::memcmp(reinterpret_cast<const void*>(kAddrDecode), kDecode, sizeof(kDecode)) == 0 &&
                       std::memcmp(reinterpret_cast<const void*>(kAddrDecodeMaskedA), kMaskedA, sizeof(kMaskedA)) == 0 &&
                       std::memcmp(reinterpret_cast<const void*>(kAddrDecodeMaskedB), kMaskedB, sizeof(kMaskedB)) == 0;
    const bool ok = known &&
        Hook(kAddrDecodeMaskedA, kMaskedA, sizeof(kMaskedA), reinterpret_cast<void*>(&Hook_DecodeMaskedA), reinterpret_cast<void**>(&o_DecodeMaskedA)) &&
        Hook(kAddrDecodeMaskedB, kMaskedB, sizeof(kMaskedB), reinterpret_cast<void*>(&Hook_DecodeMaskedB), reinterpret_cast<void**>(&o_DecodeMaskedB)) &&
        Hook(kAddrDecode, kDecode, sizeof(kDecode), reinterpret_cast<void*>(&Hook_Decode), reinterpret_cast<void**>(&o_Decode));
    if (ok) {
        static const uint8_t kCutA[] = { 0x83, 0xEC, 0x3C, 0x53, 0x55, 0x56, 0x8B, 0x74, 0x24, 0x54, 0x57, 0x8B, 0x7C, 0x24, 0x50 };
        static const uint8_t kCutB[] = { 0x83, 0xEC, 0x48, 0x53, 0x55, 0x56, 0x8B, 0xD9, 0x8B, 0x0D, 0x88, 0x0A, 0x6C, 0x00 };
        const bool cut = Hook(kAddrCutA, kCutA, sizeof(kCutA), reinterpret_cast<void*>(&Hook_CutA), reinterpret_cast<void**>(&o_CutA)) &&
                         Hook(kAddrCutB, kCutB, sizeof(kCutB), reinterpret_cast<void*>(&Hook_CutB), reinterpret_cast<void**>(&o_CutB));
        g_cutKnown = cut;
        Logger::Info("HD sprites: bank decoder @ 0x%08X hooked - upscaled frames are drawn where a store has them (occlusion cuts followed: %d).",
                     static_cast<uint32_t>(kAddrDecode), cut ? 1 : 0);
        // push -1 / push 0x66F57B / mov eax,fs:[0] / push eax / mov fs:[0],esp / sub esp,0x3C / push ebp / push edi / mov edi,ecx
        static const uint8_t kSpriteDecode[] = { 0x6A, 0xFF, 0x68, 0x7B, 0xF5, 0x66, 0x00, 0x64, 0xA1, 0x00, 0x00, 0x00, 0x00, 0x50,
                                                 0x64, 0x89, 0x25, 0x00, 0x00, 0x00, 0x00, 0x83, 0xEC, 0x3C, 0x55, 0x57, 0x8B, 0xF9 };
        const bool sprite = Hook(kAddrSpriteDecode, kSpriteDecode, sizeof(kSpriteDecode), reinterpret_cast<void*>(&Hook_SpriteDecode),
                                 reinterpret_cast<void**>(&o_SpriteDecode));
        if (!sprite) o_SpriteDecode = nullptr;
        Logger::Info("HD sprites: sprite objects followed from tick to tick (in-between frames possible): %d.", sprite ? 1 : 0);
    } else {
        Logger::Warn("HD sprites: bank decoder not recognised - sprites are magnified as before.");
    }
}

void SetVariant(const char* name) {
    const std::string wanted = name ? name : "off";
    if (wanted == g_variant && g_stores[0].tried) return;
    CloseStore(g_stores[0]);
    CloseStore(g_stores[1]);
    DropFrames();
    g_variant = wanted;
    g_stores[0].name = wanted;
    g_stores[1].name = "_common";
}

void RequestDump(const char* path) {
    std::lock_guard<std::mutex> lock(g_dumpLock);
    g_dumpPath = path ? path : "";
    g_dumpWanted.store(!g_dumpPath.empty());
}

bool DumpPending() {
    return g_dumpWanted.load();
}

void RequestRunTimeDump(const char* path) {
    std::lock_guard<std::mutex> lock(g_dumpLock);
    g_runTimeDumpPath = path ? path : "";
    g_runTimeDumpWanted.store(!g_runTimeDumpPath.empty());
}

bool RunTimeDumpPending() {
    return g_runTimeDumpWanted.load();
}

void RequestMissReport(const char* path, int ticks) {
    std::lock_guard<std::mutex> lock(g_dumpLock);
    g_missPath = path ? path : "";
    g_missTicks.store(g_missPath.empty() ? 0 : (std::max)(1, ticks) + 1);
}

bool MissReportPending() {
    return g_missTicks.load() > 0;
}

bool MissActive() {
    return g_missTicks.load(std::memory_order_relaxed) > 0;
}

void NoteFallback(const uint8_t* bits, int w, int h, int path) {
    if (g_missTicks.load(std::memory_order_relaxed) <= 0) return;
    Miss m{};
    m.path = static_cast<uint8_t>(path);
    const auto it = bits ? g_decoded.find(bits) : g_decoded.end();
    if (it == g_decoded.end()) {
        m.frame = 0xFFFFFFFFu;
        m.w = static_cast<uint16_t>(w);
        m.h = static_cast<uint16_t>(h);
    } else {
        const Decoded& d = it->second;
        m.frame = d.frame;
        m.w = d.fw;
        m.h = d.fh;
        m.why = d.checked < 0 ? 2 : 1;
        m.content = d.content;
    }
    ++g_miss[m];
}

namespace {
    // one entry of the bank's frame table and the length of its row data, read defensively
    bool ReadTableEntry(void* bank, uint32_t index, BankFrame* out, uint32_t* count, uint32_t* bytes) {
        __try {
            const auto* base = static_cast<const uint8_t*>(bank);
            const auto* first = *reinterpret_cast<const BankFrame* const*>(base + 0xC);
            const auto* last = *reinterpret_cast<const BankFrame* const*>(base + 0x10);
            if (!first || last < first) return false;
            *count = static_cast<uint32_t>(last - first);
            if (index >= *count) return false;
            *out = first[index];
            *bytes = (out->palette == 0xFFFF && out->data && out->w && out->h) ? RowDataBytes(out->data, out->w, out->h) : 0;
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }

    // "RTFR", u32 version = 1, u32 number of frames that follow, u32 first run-time frame number;
    // per frame: u32 number, u16 w, u16 h, u8 flag, u8 0, u16 palette, u32 size field, u32 bytes,
    // then `bytes` of row data (0 = none: not 16-bit row RLE, or not loaded).
    void WriteRunTimeFrames(const std::string& path) {
        FILE* f = std::fopen(path.c_str(), "wb");
        if (!f) return;
        uint32_t header[4] = { 0x52465452u, 1u, 0u, kBankFileFrames };
        std::fwrite(header, sizeof(header), 1, f);
        uint32_t written = 0, count = 0;
        for (uint32_t i = kBankFileFrames; g_bank; ++i) {
            BankFrame e{};
            uint32_t bytes = 0;
            if (!ReadTableEntry(g_bank, i, &e, &count, &bytes) || count > kBankFileFrames + 1000000u) break;
            DumpRecord rec{};
            rec.frame = i;
            rec.w = e.w;
            rec.h = e.h;
            rec.flag = e.flag;
            rec.palette = e.palette;
            rec.size = e.size;
            rec.bytes = bytes;
            std::fwrite(&rec, sizeof(rec), 1, f);
            if (bytes) std::fwrite(e.data, 1, bytes, f);
            ++written;
        }
        header[2] = written;
        std::fseek(f, 0, SEEK_SET);
        std::fwrite(header, sizeof(header), 1, f);
        std::fclose(f);
        Logger::Info("HD sprites: %u run-time frames of the bank written to %s (the bank holds %u frames).", written, path.c_str(), count);
    }

    void WriteMissReport(const std::string& path) {
        FILE* f = std::fopen(path.c_str(), "w");
        if (!f) return;
        std::vector<std::pair<Miss, unsigned>> rows(g_miss.begin(), g_miss.end());
        std::sort(rows.begin(), rows.end(), [](const auto& a, const auto& b) { return a.second > b.second; });
        static const char* const kPath[] = { "ddraw", "game", "ddraw-mirrored", "game-blend" };
        static const char* const kWhy[] = { "surface-not-from-decoder", "no-upscaled-frame", "does-not-match" };
        std::fprintf(f, "# drawn with an upscaled frame in this time: %u\n", g_drawn.load() - g_missDrawn0);
        for (const auto& row : rows) {
            const Miss& m = row.first;
            std::fprintf(f, "%u x %d %ux%u %s %s%s key=%016llx\n", row.second, static_cast<int>(m.frame), m.w, m.h,
                         kPath[m.path < 4 ? m.path : 0], kWhy[m.why < 3 ? m.why : 0],
                         m.frame != 0xFFFFFFFFu && m.frame >= kBankFileFrames ? " run-time" : "",
                         static_cast<unsigned long long>(m.content));
        }
        std::fclose(f);
    }
}

// main thread, once per game tick
void OnGameTick() {
    static const bool s_relief = (MemoryOpt::AddRelief(&ReliefCache), true);
    (void)s_relief;
    const int missLeft = g_missTicks.load(std::memory_order_relaxed);
    if (missLeft > 0) {
        std::string path;
        {
            std::lock_guard<std::mutex> lock(g_dumpLock);
            path = g_missPath;
        }
        static int s_started = 0;
        if (s_started == 0) {         // first tick of a collection
            g_miss.clear();
            g_missDrawn0 = g_drawn.load();
            s_started = 1;
        }
        if (missLeft == 1) {
            WriteMissReport(path);
            s_started = 0;
        }
        g_missTicks.store(missLeft - 1);
    }
    if (g_runTimeDumpWanted.load(std::memory_order_relaxed)) {
        std::string path;
        {
            std::lock_guard<std::mutex> lock(g_dumpLock);
            path = g_runTimeDumpPath;
        }
        WriteRunTimeFrames(path);
        g_runTimeDumpWanted.store(false);
    }
    if (!g_dumpWanted.load(std::memory_order_relaxed)) return;
    std::string path;
    {
        std::lock_guard<std::mutex> lock(g_dumpLock);
        path = g_dumpPath;
    }
    if (FILE* f = std::fopen(path.c_str(), "w")) {
        // one line per sprite surface: which bank frame it holds
        for (const auto& kv : g_decoded) {
            const Decoded& d = kv.second;
            std::fprintf(f, "%u %ux%u surface %ux%u %s tone=%u flag=%u hd=%d key=%016llx\n", d.frame, d.fw, d.fh, d.w, d.h,
                         d.lossless ? "lossless" : "blocks", d.tone, d.flag, d.checked, static_cast<unsigned long long>(d.content));
        }
        std::fclose(f);
    }
    g_dumpWanted.store(false);
}

bool TryStretch(const Buf& dst, const RECT& d, const RECT& clip, const Buf& src, const RECT& s, uint16_t key) {
    if (!o_Decode || !g_cutKnown || key != kKey) return false;
    const Decoded* rec = nullptr;
    const Ready* hd = Lookup(src, &rec);
    if (!hd) return false;
    // destination pixel (X, Y) shows HD pixel (2*s.left + X - d.left, 2*s.top + Y - d.top) and
    // belongs to pixel (hx/2, hy/2) of the surface; beyond the frame the surface is transparent
    int offX = 2 * s.left - d.left, offY = 2 * s.top - d.top;
    // a level animation: gliding between its steps, in-between frames (see AnimateLevelSprite)
    bool glided = false;
    if (AnimateLevelSprite(dst, src, *rec, *hd, offX, offY, glided)) return true;
    // moved by the glide, the frame reaches out of the blit's rectangle: the whole surface is its area
    RECT area = clip;
    if (glided) area = RECT{ 0, 0, dst.w, dst.h };
    const bool cut = rec->masked;
    for (int y = area.top; y < area.bottom; ++y) {
        const int hy = y + offY;
        if (hy < 0 || hy >= hd->h) continue;
        const uint16_t* row = hd->px.data() + static_cast<size_t>(hy) * hd->w;
        const auto* low = reinterpret_cast<const uint16_t*>(src.bits + static_cast<size_t>(hy >> 1) * src.pitch);
        auto* out = reinterpret_cast<uint16_t*>(dst.bits + static_cast<size_t>(y) * dst.pitch);
        const int x0 = (std::max)(static_cast<int>(area.left), -offX);
        const int x1 = (std::min)(static_cast<int>(area.right), hd->w - offX);
        for (int x = x0; x < x1; ++x) {
            const int hx = x + offX;
            uint16_t p = row[hx];
            if (p == kKey) continue;
            if (cut || p == kMarker) {
                // the surface has the last word: hidden behind something (colour key), and for a
                // shadow pixel the colour the game gave it
                const uint16_t l = low[hx >> 1];
                if (l == kKey) continue;
                if (p == kMarker) p = l;
            }
            out[x] = p;
        }
    }
    g_drawn.fetch_add(1, std::memory_order_relaxed);
    return true;
}

bool TryShadowBlit(const uint16_t* src, uint16_t* dst, uint32_t cols, uint32_t rows,
                   int srcPitch, int dstPitch, uint32_t factor, uint32_t marker, bool keyed) {
    if (!o_Decode || !g_cutKnown) return false;
    Buf sb{}, db{};
    if (!FindLockedBuf(src, sb) || !FindLockedBuf(dst, db) || sb.bits == db.bits || sb.pitch != srcPitch || db.pitch != dstPitch) {
        return false;
    }
    const Decoded* rec = nullptr;
    const Ready* hd = Lookup(sb, &rec);
    if (!hd) return false;
    const size_t sOff = static_cast<size_t>(reinterpret_cast<const uint8_t*>(src) - sb.bits);
    const size_t dOff = static_cast<size_t>(reinterpret_cast<const uint8_t*>(dst) - db.bits);
    const int sx = static_cast<int>((sOff % static_cast<size_t>(sb.pitch)) / 2), sy = static_cast<int>(sOff / static_cast<size_t>(sb.pitch));
    const int dx = static_cast<int>((dOff % static_cast<size_t>(db.pitch)) / 2), dy = static_cast<int>(dOff / static_cast<size_t>(db.pitch));
    if (dx + static_cast<int>(cols) * 2 > db.w || dy + static_cast<int>(rows) * 2 > db.h ||
        sx + static_cast<int>(cols) > sb.w || sy + static_cast<int>(rows) > sb.h) {
        return false;
    }

    if (TraceActive()) { // test harness: where every sprite frame is drawn (top-left corner of the whole frame)
        char text[160];
        std::snprintf(text, sizeof(text), "SPR sprite=%p frame=%u prev=%u at=(%d,%d) size=%dx%d cut=%d phase=%.2f",
                      rec->sprite, rec->frame, rec->prev, dx - 2 * sx, dy - 2 * sy, hd->w, hd->h, rec->masked ? 1 : 0, Timing::RenderPhase());
        TraceMark(text);
    }

    // In-between frame: the sprite showed another frame before this one, this picture lies in the
    // first half of the step (FindBetween), and the store has a frame half-way between the two. What
    // the game cut out of the decoded frame (hidden behind something) is cut out of it as well.
    if (keyed && rec->prev != rec->frame && rec->age < 4 && g_betweenOn.load(std::memory_order_relaxed) &&
        rec->fw <= sb.w && rec->fh <= sb.h && hd->w == rec->fw * 2 && hd->h == rec->fh * 2) {
        const float phase = Timing::RenderPhase();
        // test harness: every picture of the step's first tick shows the in-between frame
        const float elapsed = (DebugFlags() & 16u) ? 0.0f : static_cast<float>(rec->age) + phase;
        const ptrdiff_t entry = phase >= 0.0f ? FindBetween(rec->prev, rec->frame, elapsed, rec->heldPrev) : -1;
        if (entry >= 0) {
            int ox = 0, oy = 0;
            static std::vector<uint8_t> hidden;
            const bool cutNow = rec->masked && HiddenMap(sb, *rec, *hd, hidden);
            const int fw = rec->fw, fh = rec->fh;
            if (const Ready* mid = GetBetween(static_cast<size_t>(entry), rec->frame, rec->tone, &ox, &oy)) {
                DrawBetween(*mid, db, dx - 2 * sx + ox, dy - 2 * sy + oy, factor, cutNow ? hidden.data() : nullptr, fw, fh, ox, oy);
                if (TraceActive()) {
                    char text[120];
                    std::snprintf(text, sizeof(text), "BTW %u->%u at=(%d,%d) size=%dx%d", rec->prev, rec->frame,
                                  dx - 2 * sx + ox, dy - 2 * sy + oy, mid->w, mid->h);
                    TraceMark(text);
                }
                g_betweenDrawn.fetch_add(1, std::memory_order_relaxed);
                g_drawn.fetch_add(1, std::memory_order_relaxed);
                return true;
            }
        }
    }

    // In the upscaled frame the shadow is the bank's marker 0x001F; in the surface the game has
    // replaced it by a colour of its own and passes that colour as `marker` (0x2964 by day).
    const auto* mask = reinterpret_cast<const uint16_t*>(kAddrSpanMask);
    const int32_t mul = static_cast<int16_t>(static_cast<uint16_t>(factor << 6));
    const bool cut = rec->masked;
    // SSE2, 8 HD pixels at a time, for the usual keyed sprite (2026-11-17: in the forest of the
    // camp's first mission the trees' HD frames took ~9 ms of an 11 ms frame here, pixel by pixel):
    // transparent or hidden pixels stay, shadow pixels darken what lies below (one by one, they
    // are few), the rest is the HD pixel - exactly what the loop below does for each pixel.
    const __m128i vKey = _mm_set1_epi16(static_cast<short>(kKey));
    const __m128i vShadowA = _mm_set1_epi16(static_cast<short>(kMarker));
    const __m128i vShadowB = _mm_set1_epi16(static_cast<short>(marker & 0xFFFF));
    const __m128i vAll = _mm_set1_epi16(-1);
    for (int y = 0; y < static_cast<int>(rows) * 2; ++y) {
        const int hy = 2 * sy + y;
        if (hy >= hd->h) break;
        const uint16_t* row = hd->px.data() + static_cast<size_t>(hy) * hd->w;
        const auto* low = reinterpret_cast<const uint16_t*>(sb.bits + static_cast<size_t>(sy + (y >> 1)) * sb.pitch) + sx;
        auto* out = reinterpret_cast<uint16_t*>(db.bits + static_cast<size_t>(dy + y) * db.pitch) + dx;
        const int n = (std::min)(static_cast<int>(cols) * 2, hd->w - 2 * sx);
        int x = 0;
        if (keyed && marker <= 0xFFFFu) {
            const uint16_t* hp = row + 2 * sx;
            for (; x + 8 <= n; x += 8) {
                const __m128i p = _mm_loadu_si128(reinterpret_cast<const __m128i*>(hp + x));
                __m128i skip = _mm_cmpeq_epi16(p, vKey);
                if (cut) {
                    const __m128i l4 = _mm_loadl_epi64(reinterpret_cast<const __m128i*>(low + (x >> 1)));
                    skip = _mm_or_si128(skip, _mm_cmpeq_epi16(_mm_unpacklo_epi16(l4, l4), vKey));
                }
                const __m128i shadow = _mm_andnot_si128(skip, _mm_or_si128(_mm_cmpeq_epi16(p, vShadowA), _mm_cmpeq_epi16(p, vShadowB)));
                const __m128i write = _mm_andnot_si128(_mm_or_si128(skip, shadow), vAll);
                const int wm = _mm_movemask_epi8(write), sm = _mm_movemask_epi8(shadow);
                if (wm) {
                    auto* op = reinterpret_cast<__m128i*>(out + x);
                    if (wm == 0xFFFF) {
                        _mm_storeu_si128(op, p);
                    } else {
                        const __m128i o = _mm_loadu_si128(op);
                        _mm_storeu_si128(op, _mm_or_si128(_mm_and_si128(write, p), _mm_andnot_si128(write, o)));
                    }
                }
                if (sm) {
                    for (int i = 0; i < 8; ++i) {
                        if (sm & (1 << (2 * i))) out[x + i] = Darken565(out[x + i], mul, mask);
                    }
                }
            }
        }
        for (; x < n; ++x) {
            const uint32_t p = row[2 * sx + x];
            if (p == kKey) {
                if (keyed) continue;
                out[x] = static_cast<uint16_t>(low[x >> 1]); // not keyed: the surface's own pixel
                continue;
            }
            if (cut && low[x >> 1] == kKey) continue; // hidden behind something
            if (p == kMarker || p == marker) out[x] = Darken565(out[x], mul, mask);
            else out[x] = static_cast<uint16_t>(p);
        }
    }
    g_drawn.fetch_add(1, std::memory_order_relaxed);
    return true;
}

bool TryBlendBlit(const uint16_t* src, uint16_t* dst, uint32_t cols, uint32_t rows, int srcPitch, int dstPitch, uint32_t key) {
    if (!o_Decode || !g_cutKnown) return false;
    Buf sb{}, db{};
    if (!FindLockedBuf(src, sb) || !FindLockedBuf(dst, db) || sb.bits == db.bits || sb.pitch != srcPitch || db.pitch != dstPitch) {
        return false;
    }
    const Decoded* rec = nullptr;
    const Ready* hd = Lookup(sb, &rec);
    if (!hd) return false;
    const size_t sOff = static_cast<size_t>(reinterpret_cast<const uint8_t*>(src) - sb.bits);
    const size_t dOff = static_cast<size_t>(reinterpret_cast<const uint8_t*>(dst) - db.bits);
    const int sx = static_cast<int>((sOff % static_cast<size_t>(sb.pitch)) / 2), sy = static_cast<int>(sOff / static_cast<size_t>(sb.pitch));
    const int dx = static_cast<int>((dOff % static_cast<size_t>(db.pitch)) / 2), dy = static_cast<int>(dOff / static_cast<size_t>(db.pitch));
    if (dx + static_cast<int>(cols) * 2 > db.w || dy + static_cast<int>(rows) * 2 > db.h ||
        sx + static_cast<int>(cols) > sb.w || sy + static_cast<int>(rows) > sb.h) {
        return false;
    }
    // The game's routine (0x005E8B10), per pixel that is not the colour key:
    //     alpha = min(255, upper five bits of green * 16);  out = src * alpha / 256 + dst * (256 - alpha) / 256
    // per channel, with the channel masks of 5-6-5. Same arithmetic here, for every HD pixel.
    const bool cut = rec->masked;
    for (int y = 0; y < static_cast<int>(rows) * 2; ++y) {
        const int hy = 2 * sy + y;
        if (hy >= hd->h) break;
        const uint16_t* row = hd->px.data() + static_cast<size_t>(hy) * hd->w;
        const auto* low = reinterpret_cast<const uint16_t*>(sb.bits + static_cast<size_t>(sy + (y >> 1)) * sb.pitch) + sx;
        auto* out = reinterpret_cast<uint16_t*>(db.bits + static_cast<size_t>(dy + y) * db.pitch) + dx;
        const int n = (std::min)(static_cast<int>(cols) * 2, hd->w - 2 * sx);
        for (int x = 0; x < n; ++x) {
            const uint32_t s = row[2 * sx + x];
            if (s == key || s == kKey) continue;
            if (cut && low[x >> 1] == kKey) continue;
            uint32_t a = (s >> 2) & 0x1F0;
            if (a == 0) continue;
            if (a > 0xFF) a = 0xFF;
            const uint32_t ia = 0x100 - a, d = out[x];
            const uint32_t r = (((((s >> 8) & 0xF8) * a) >> 8) & 0xF8) + (((((d >> 8) & 0xF8) * ia) >> 8) & 0xF8);
            const uint32_t g = (((((s >> 3) & 0xFC) * a) >> 8) & 0xFC) + (((((d >> 3) & 0xFC) * ia) >> 8) & 0xFC);
            const uint32_t b = ((((s & 0x1F) << 3) * a) >> 11) + ((((d & 0x1F) << 3) * ia) >> 11);
            out[x] = static_cast<uint16_t>((r << 8) + (g << 3) + b);
        }
    }
    g_drawn.fetch_add(1, std::memory_order_relaxed);
    return true;
}

void OnSurfaceWritten(const uint8_t* bits) {
    if (g_decoded.empty()) return;
    const auto it = g_decoded.find(bits);
    if (it != g_decoded.end()) g_decoded.erase(it);
}

unsigned FramesDrawn() {
    return g_drawn.load(std::memory_order_relaxed);
}

void OnTickFrame() {
    ++g_tick;
}

void SetBetween(bool on) {
    g_betweenOn.store(on);
}

bool BetweenOn() {
    return g_betweenOn.load(std::memory_order_relaxed);
}

bool BetweenAvailable() {
    OpenBetween();
    return o_SpriteDecode != nullptr && (!g_between.empty() || !g_betweenMore.empty() || !g_betweenAnim.empty());
}

unsigned BetweenDrawn() {
    return g_betweenDrawn.load(std::memory_order_relaxed);
}

double WorstColourDiff() {
    return g_worstColourDiff;
}

} // namespace DDM::HD::Sprites
