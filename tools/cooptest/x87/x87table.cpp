// x87table - a table of x87 transcendental results for the co-op gate G1a (docs\COOP_PLAN.md 2.8, 4.6, 6.4).
//
// Co-op is lockstep: both PCs must compute the game bit for bit the same. Game.exe (VC6, x87 only) uses
// fsin / fcos / fptan / fpatan / fyl2x inline and f2xm1 / fscale through the CRT; the results of those
// instructions are not fixed by IEEE 754 to the last bit and may differ between processor makers.
// This program runs each instruction over 1 048 576 fixed arguments with the control word of the game and
// writes hashes of the results. Two result files (the user's PC, the partner's PC) are then compared.
//
//   x87table.exe                    compute, write x87table_result.txt next to the program
//   x87table.exe compare a.txt b.txt
//   x87table.exe dump <op> <block>  every argument and result of one block (to pin a difference exactly)
//
// One file, x86, MSVC, /MT, no dependencies. No game, no network.

#include <windows.h>
#include <intrin.h>
#include <emmintrin.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cstdarg>
#include <cstddef>
#include <functional>
#include <map>
#include <string>
#include <vector>

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;

#ifndef X87TABLE_VERSION
#define X87TABLE_VERSION "1.0"
#endif
#define FORMAT_VERSION 1

static const u32 kBlockSize = 1024;                   // arguments per block
static const u32 kBlocks = 1024;                      // blocks per instruction
static const u32 kArgs = kBlockSize * kBlocks;        // 1 048 576 arguments per instruction
static const u32 kSamples = 8;                        // full values kept for the first arguments of every class
static const u16 kGameCw = 0x027F;                    // Game.exe: CRT start-up _controlfp(_PC_53, _MCW_PC) at 0x00645B48

// ------------------------------------------------------------------------------------------------------------
//  80-bit values
// ------------------------------------------------------------------------------------------------------------

#pragma pack(push, 1)
struct Ext { u64 m; u16 se; };                        // the x87 "tbyte": mantissa (explicit integer bit), sign + exponent
#pragma pack(pop)

struct Arg { Ext a; u8 pad0[6]; Ext b; u8 pad1[6]; }; // a at +0, b at +16 (see the roles in kSets)
struct Res { Ext e; u8 pad0[6]; u64 d; u32 f; u32 pad1; }; // 80-bit result, the same stored as double and as float

static_assert(sizeof(Ext) == 10, "Ext");
static_assert(sizeof(Arg) == 32 && offsetof(Arg, b) == 16, "Arg");
static_assert(sizeof(Res) == 32 && offsetof(Res, d) == 16 && offsetof(Res, f) == 24, "Res");

static inline u32 bits_f32(float f) { u32 b; memcpy(&b, &f, 4); return b; }
static inline u64 bits_f64(double d) { u64 b; memcpy(&b, &d, 8); return b; }
static inline float f32_bits(u32 b) { float f; memcpy(&f, &b, 4); return f; }
static inline double f64_bits(u64 b) { double d; memcpy(&d, &b, 8); return d; }

static const u64 kMsb = 0x8000000000000000ull;

static Ext XE(u32 se, u64 m) { Ext e; e.m = m; e.se = (u16)se; return e; }

// float / double bit patterns -> the 80-bit value the x87 loads from them (integer code only)
static Ext FB(u32 b)
{
    u32 s = b >> 31, e = (b >> 23) & 0xFF;
    u64 f = b & 0x7FFFFF;
    if (e == 0) {
        if (f == 0) return XE(s << 15, 0);
        u32 ex = 16383 + 63 - 149;
        while (!(f & kMsb)) { f <<= 1; ex--; }
        return XE((s << 15) | ex, f);
    }
    if (e == 0xFF) return XE((s << 15) | 0x7FFF, kMsb | (f << 40));
    return XE((s << 15) | (e - 127 + 16383), kMsb | (f << 40));
}
static Ext DB(u64 b)
{
    u32 s = (u32)(b >> 63), e = (u32)((b >> 52) & 0x7FF);
    u64 f = b & 0xFFFFFFFFFFFFFull;
    if (e == 0) {
        if (f == 0) return XE(s << 15, 0);
        u32 ex = 16383 + 63 - 1074;
        while (!(f & kMsb)) { f <<= 1; ex--; }
        return XE((s << 15) | ex, f);
    }
    if (e == 0x7FF) return XE((s << 15) | 0x7FFF, kMsb | (f << 11));
    return XE((s << 15) | (e - 1023 + 16383), kMsb | (f << 11));
}
static inline Ext EF(float f) { return FB(bits_f32(f)); }
static inline Ext ED(double d) { return DB(bits_f64(d)); }
static inline Ext P2(int k) { return XE(16383 + k, kMsb); }           // 2^k
static inline Ext neg(Ext e) { e.se ^= 0x8000; return e; }
static inline Ext pos(Ext e) { e.se &= 0x7FFF; return e; }

// a neighbour: the mantissa moved by delta (delta < 2^62), renormalised
static Ext ext_nudge(Ext e, u64 delta, bool up)
{
    u32 ex = e.se & 0x7FFF;
    if (ex == 0 || ex == 0x7FFF || !(e.m & kMsb)) return e;
    u64 m = e.m;
    if (up) {
        u64 n = m + delta;
        if (n < m) { n = (n >> 1) | kMsb; if (++ex >= 0x7FFF) return e; }
        m = n;
    } else {
        u64 n = m - delta;
        if (!(n & kMsb)) { n <<= 1; if (--ex == 0) return e; }
        m = n;
    }
    return XE((e.se & 0x8000) | ex, m);
}

static const Ext X_ZERO = { 0, 0 };
static const Ext X_ONE = { kMsb, 0x3FFF };
static const Ext X_PI = { 0xC90FDAA22168C235ull, 0x4000 };      // what fldpi loads (round to nearest)
static const Ext X_LG2 = { 0x9A209A84FBCFF799ull, 0x3FFD };     // fldlg2
static const Ext X_LN2 = { 0xB17217F7D1CF79ACull, 0x3FFE };     // fldln2
static const Ext X_INF = { kMsb, 0x7FFF };
static const Ext X_QNAN = { 0xC000000000000000ull, 0x7FFF };
static const Ext X_SNAN = { 0xA000000000000000ull, 0x7FFF };
static const Ext X_MAX = { 0xFFFFFFFFFFFFFFFFull, 0x7FFE };
static const Ext X_MINN = { kMsb, 0x0001 };                     // smallest normal
static const Ext X_DENMIN = { 1, 0 };
static const Ext X_DENMAX = { 0x7FFFFFFFFFFFFFFFull, 0 };

static const double PI_D = 3.141592653589793;
static const double TWO_PI_D = 6.283185307179586;
static const double HALF_PI_D = 1.5707963267948966;
static const u32 PI_F = 0x40490FDB;          // 3.1415927f  (Game.exe 0x005FCB2A)
static const u32 TWO_PI_F = 0x40C90FDB;      // 6.2831855f  (Game.exe [0x006775B8])
static const u32 HALF_PI_F = 0x3FC90FDB;     // 1.5707964f  (Game.exe [0x00677DBC])

// ------------------------------------------------------------------------------------------------------------
//  The measured instructions
// ------------------------------------------------------------------------------------------------------------

enum { SET_ANGLE, SET_ATAN, SET_YL2X, SET_2XM1, SET_SCALE, SET_PREM, SET_SQRT, SET_POW, SET_COUNT };
enum { OP_FSIN, OP_FCOS, OP_FPTAN, OP_FPATAN, OP_FYL2X, OP_F2XM1, OP_FSCALE, OP_FPREM, OP_FSQRT, OP_POW, OP_COUNT };

struct OpDef { const char* name; int set; const char* what; };
static const OpDef kOps[OP_COUNT] = {
    { "fsin",   SET_ANGLE, "sin(a)" },
    { "fcos",   SET_ANGLE, "cos(a)" },
    { "fptan",  SET_ANGLE, "tan(a); the pushed 1.0 is dropped, as the game does" },
    { "fpatan", SET_ATAN,  "atan2(a, b): a = y in st1, b = x in st0" },
    { "fyl2x",  SET_YL2X,  "a * log2(b): a = y in st1, b = x in st0" },
    { "f2xm1",  SET_2XM1,  "2^a - 1, |a| <= 1" },
    { "fscale", SET_SCALE, "b * 2^trunc(a): a = scale in st1, b in st0" },
    { "fprem",  SET_PREM,  "b mod a, repeated until C2 = 0 (as fmod does): a = divisor in st1, b in st0" },
    { "fsqrt",  SET_SQRT,  "sqrt(a) - IEEE control: must be equal on every processor" },
    { "pow",    SET_POW,   "chain of Game.exe _CIpow 0x00643052: fyl2x, frndint, f2xm1, fscale; a = exponent, b = base" },
};

struct ClassDef { const char* name; u32 blocks; };
struct SetDef { const char* name; int nargs; std::vector<ClassDef> classes; };
static const SetDef kSets[SET_COUNT] = {
    { "angle", 1, { {"edge",8}, {"game-phase",192}, {"float-0..2pi",256}, {"float-pm8pi",128}, {"degrees",64},
                    {"near-k*pi/2",128}, {"double-pm2pi",64}, {"ext-pm8",32}, {"small",64}, {"large",88} } },
    { "atan",  2, { {"edge",8}, {"game-atan-quotient",384}, {"game-acos-chain",192}, {"float-atan2",256},
                    {"double-ext",120}, {"scales",64} } },
    { "yl2x",  2, { {"edge",8}, {"game-log10-int",128}, {"game-pow",512}, {"ln-log2",128}, {"x-near-1",120},
                    {"generic",128} } },
    { "2xm1",  1, { {"edge",8}, {"pow-frac-double",384}, {"frac-ext",128}, {"uniform-pm1",384}, {"small",120} } },
    { "scale", 2, { {"edge",8}, {"pow-chain",512}, {"generic",376}, {"overflow-underflow",128} } },
    { "prem",  2, { {"edge",8}, {"fmod-angle",384}, {"float-generic",384}, {"double-ext",184},
                    {"big-exponent-gap",64} } },
    { "sqrt",  1, { {"edge",8}, {"length-sq",512}, {"float",256}, {"double-ext",248} } },
    { "pow",   2, { {"edge",8}, {"float-common-exp",384}, {"float-random-exp",384}, {"double",248} } },
};

static void locate_class(u32 set, u32 block, u32& cls, u32& blockInClass)
{
    u32 start = 0;
    const auto& c = kSets[set].classes;
    for (u32 i = 0; i < c.size(); i++) {
        if (block < start + c[i].blocks) { cls = i; blockInClass = block - start; return; }
        start += c[i].blocks;
    }
    cls = (u32)c.size() - 1; blockInClass = 0;
}
// One block of an instruction under the control word cw. Results: 80-bit, and stored as double and as float
// by the x87 itself (fst qword / fst dword), which is how the game stores them.
#pragma warning(push)
#pragma warning(disable : 4100)   // parameters are used from inline assembler only
static void x87_block(int op, const Arg* args, Res* res, u32 n, u16 cw)
{
    u16 saved = 0;
    u16 cwv = cw;
    __asm {
        fnstcw saved
        fninit
        fldcw cwv
    }
    switch (op) {
    case OP_FSIN:
        __asm {
            mov esi, args
            mov edi, res
            mov ecx, n
        Lsin:
            fld tbyte ptr [esi]
            fsin
            fst qword ptr [edi + 16]
            fst dword ptr [edi + 24]
            fstp tbyte ptr [edi]
            add esi, 32
            add edi, 32
            dec ecx
            jnz Lsin
        }
        break;
    case OP_FCOS:
        __asm {
            mov esi, args
            mov edi, res
            mov ecx, n
        Lcos:
            fld tbyte ptr [esi]
            fcos
            fst qword ptr [edi + 16]
            fst dword ptr [edi + 24]
            fstp tbyte ptr [edi]
            add esi, 32
            add edi, 32
            dec ecx
            jnz Lcos
        }
        break;
    case OP_FPTAN:
        // Game.exe 0x0047B95E, 0x004A17B2: fptan, fstp st(0). With C2 set (|a| >= 2^63) nothing is pushed.
        // The unit is reset after every argument: the stack depth after an invalid operand is not relied on.
        __asm {
            mov esi, args
            mov edi, res
            mov ecx, n
        Ltan:
            fld tbyte ptr [esi]
            fptan
            fnstsw ax
            test ah, 4
            jnz Ltan_store
            fstp st(0)
        Ltan_store:
            fst qword ptr [edi + 16]
            fst dword ptr [edi + 24]
            fstp tbyte ptr [edi]
            fninit
            fldcw cwv
            add esi, 32
            add edi, 32
            dec ecx
            jnz Ltan
        }
        break;
    case OP_FPATAN:
        __asm {
            mov esi, args
            mov edi, res
            mov ecx, n
        Latan:
            fld tbyte ptr [esi]
            fld tbyte ptr [esi + 16]
            fpatan
            fst qword ptr [edi + 16]
            fst dword ptr [edi + 24]
            fstp tbyte ptr [edi]
            add esi, 32
            add edi, 32
            dec ecx
            jnz Latan
        }
        break;
    case OP_FYL2X:
        __asm {
            mov esi, args
            mov edi, res
            mov ecx, n
        Lyl2x:
            fld tbyte ptr [esi]
            fld tbyte ptr [esi + 16]
            fyl2x
            fst qword ptr [edi + 16]
            fst dword ptr [edi + 24]
            fstp tbyte ptr [edi]
            add esi, 32
            add edi, 32
            dec ecx
            jnz Lyl2x
        }
        break;
    case OP_F2XM1:
        __asm {
            mov esi, args
            mov edi, res
            mov ecx, n
        L2xm1:
            fld tbyte ptr [esi]
            f2xm1
            fst qword ptr [edi + 16]
            fst dword ptr [edi + 24]
            fstp tbyte ptr [edi]
            add esi, 32
            add edi, 32
            dec ecx
            jnz L2xm1
        }
        break;
    case OP_FSCALE:
        __asm {
            mov esi, args
            mov edi, res
            mov ecx, n
        Lscale:
            fld tbyte ptr [esi]
            fld tbyte ptr [esi + 16]
            fscale
            fst qword ptr [edi + 16]
            fst dword ptr [edi + 24]
            fstp tbyte ptr [edi]
            fstp st(0)
            add esi, 32
            add edi, 32
            dec ecx
            jnz Lscale
        }
        break;
    case OP_FPREM:
        // One fprem only reduces the exponent gap by up to 63 (how much is left to the processor); code that
        // uses it (CRT fmod) repeats until C2 = 0, and that final remainder is exact. The loop is bounded.
        __asm {
            mov esi, args
            mov edi, res
            mov ecx, n
        Lprem:
            fld tbyte ptr [esi]
            fld tbyte ptr [esi + 16]
            mov edx, 4096
        Lprem_again:
            fprem
            fnstsw ax
            test ah, 4
            jz Lprem_done
            dec edx
            jnz Lprem_again
        Lprem_done:
            fst qword ptr [edi + 16]
            fst dword ptr [edi + 24]
            fstp tbyte ptr [edi]
            fstp st(0)
            add esi, 32
            add edi, 32
            dec ecx
            jnz Lprem
        }
        break;
    case OP_FSQRT:
        __asm {
            mov esi, args
            mov edi, res
            mov ecx, n
        Lsqrt:
            fld tbyte ptr [esi]
            fsqrt
            fst qword ptr [edi + 16]
            fst dword ptr [edi + 24]
            fstp tbyte ptr [edi]
            add esi, 32
            add edi, 32
            dec ecx
            jnz Lsqrt
        }
        break;
    case OP_POW:
        // Game.exe _CIpow, the path of a positive finite base: fyl2x at 0x0064309F, then the routine at
        // 0x006479E0 copied byte for byte: fld st(0); frndint; fsubr st(1),st; fxch; fchs; f2xm1; fld1; faddp;
        // fscale; fstp st(1). The subtraction and the addition are rounded by the precision control.
        __asm {
            mov esi, args
            mov edi, res
            mov ecx, n
        Lpow:
            fld tbyte ptr [esi]
            fld tbyte ptr [esi + 16]
            fyl2x
            _emit 0xD9
            _emit 0xC0
            _emit 0xD9
            _emit 0xFC
            _emit 0xDC
            _emit 0xE1
            _emit 0xD9
            _emit 0xC9
            _emit 0xD9
            _emit 0xE0
            _emit 0xD9
            _emit 0xF0
            _emit 0xD9
            _emit 0xE8
            _emit 0xDE
            _emit 0xC1
            _emit 0xD9
            _emit 0xFD
            _emit 0xDD
            _emit 0xD9
            fst qword ptr [edi + 16]
            fst dword ptr [edi + 24]
            fstp tbyte ptr [edi]
            add esi, 32
            add edi, 32
            dec ecx
            jnz Lpow
        }
        break;
    }
    __asm {
        fnclex
        fldcw saved
    }
}

// the constants the processor loads itself, under cw: fldpi, fldl2e, fldl2t, fldlg2, fldln2
static void x87_consts(Ext* out5, u16 cw)
{
    u16 saved = 0;
    u16 cwv = cw;
    __asm {
        fnstcw saved
        fninit
        fldcw cwv
        mov eax, out5
        fldpi
        fstp tbyte ptr [eax]
        fldl2e
        fstp tbyte ptr [eax + 10]
        fldl2t
        fstp tbyte ptr [eax + 20]
        fldlg2
        fstp tbyte ptr [eax + 30]
        fldln2
        fstp tbyte ptr [eax + 40]
        fnclex
        fldcw saved
    }
}
static u16 x87_get_cw()
{
    u16 cw = 0;
    __asm { fnstcw cw }
    return cw;
}
static double ext_to_double(const Ext* e)        // for the human-readable approximation only
{
    double d = 0;
    __asm {
        mov eax, e
        fld tbyte ptr [eax]
        fstp qword ptr d
        fnclex
    }
    return d;
}
#pragma warning(pop)

// ------------------------------------------------------------------------------------------------------------
//  Arguments: fixed, the same on every PC. Integer code and plain IEEE double arithmetic (SSE2) only -
//  no library function, nothing the x87 could round differently. The file carries a hash of every set.
// ------------------------------------------------------------------------------------------------------------

static u64 mix64(u64 z)
{
    z += 0x9E3779B97F4A7C15ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}
struct Gen {
    u32 set, base;      // base = index of the first argument of the block
    u64 r(u32 j, u32 stream) const { return mix64(mix64(((u64)(set + 1) << 32) | (base + j)) + stream); }
};

static inline double U(u64 r) { return (double)(long long)(r >> 11) * 0x1p-53; }            // [0, 1)
static inline double uni(u64 r, double lo, double hi) { return lo + (hi - lo) * U(r); }
static inline float unif(u64 r, double lo, double hi) { return (float)uni(r, lo, hi); }
static double sse_sqrt(double x) { __m128d v = _mm_set_sd(x); return _mm_cvtsd_f64(_mm_sqrt_sd(v, v)); }

// random mantissa, exponent uniform in [emin, emax], random sign
static Ext FR(u64 r, int emin, int emax)
{
    int e = emin + (int)((r >> 32) % (u64)(emax - emin + 1));
    return FB(((u32)(r >> 63) << 31) | ((u32)(e + 127) << 23) | (u32)(r & 0x7FFFFF));
}
static Ext DR(u64 r, u64 r2, int emin, int emax)
{
    int e = emin + (int)((r2 >> 8) % (u64)(emax - emin + 1));
    return DB(((r2 & 1) << 63) | ((u64)(e + 1023) << 52) | (r & 0xFFFFFFFFFFFFFull));
}
static Ext XR(u64 r, u64 r2, int emin, int emax)
{
    int e = emin + (int)((r2 >> 8) % (u64)(emax - emin + 1));
    return XE(((u32)(r2 & 1) << 15) | (u32)(16383 + e), r | kMsb);
}

static std::vector<Ext> g_spAngle, g_spAtan, g_spYl2xY, g_spYl2xX, g_sp2xm1, g_spScaleS, g_spScaleX, g_spPrem,
                        g_spSqrt, g_spPowX, g_spPowY;

static void P(std::vector<Ext>& v, Ext e) { v.push_back(e); }
static void PM(std::vector<Ext>& v, Ext e) { v.push_back(e); v.push_back(neg(e)); }

static void init_specials()
{
    static const float fl[] = { 1e-30f, 1e-20f, 1e-10f, 1e-5f, 1e-3f, 0.01f, 0.1f, 0.04546f, 0.07634f, 0.12321f,
                                0.3f, 0.5f, 0.7f, 1.0f, 1.4f, 1.5f, 2.0f, 3.0f, 4.0f, 5.0f, 6.0f, 7.0f, 8.0f,
                                10.0f, 45.0f, 90.0f, 100.0f, 180.0f, 360.0f, 1000.0f, 1e4f, 1e6f };
    static const double piq[] = { 1.0 / 6, 0.25, 1.0 / 3, 0.5, 2.0 / 3, 0.75, 1.0, 1.25, 1.5, 1.75, 2.0, 3.0, 4.0 };

    // --- angles (fsin, fcos, fptan) ---
    auto& a = g_spAngle;
    PM(a, X_ZERO);
    PM(a, FB(1)); PM(a, FB(0x007FFFFF)); PM(a, FB(0x00800000));
    PM(a, DB(1)); PM(a, DB(0x0010000000000000ull));
    PM(a, X_DENMIN); PM(a, X_DENMAX); PM(a, X_MINN);
    for (float f : fl) PM(a, EF(f));
    PM(a, ED(0.30000001192092896));                 // Game.exe [0x00677B60]: the constant argument of fptan 0x0047B95E
    PM(a, ED(0.5));                                 // Game.exe [0x006774B8]: the constant argument of fcos 0x004864E1
    PM(a, ED(0.3)); PM(a, ED(0.1)); PM(a, ED(0.01));
    for (double q : piq) { PM(a, EF((float)(q * PI_D))); PM(a, ED(q * PI_D)); }
    PM(a, FB(PI_F)); PM(a, FB(TWO_PI_F)); PM(a, FB(HALF_PI_F));
    for (int k = -2; k <= 1; k++) {                 // pi/4, pi/2, pi, 2pi as the processor holds them, and neighbours
        Ext p = XE(0x4000 + k, X_PI.m);
        PM(a, p); PM(a, ext_nudge(p, 1, true)); PM(a, ext_nudge(p, 1, false));
    }
    PM(a, FB(0x3C8EFA35)); PM(a, ED(0.017453292519943295));     // pi/180
    for (int k = -64; k <= 62; k++) PM(a, P2(k));
    PM(a, XE(16383 + 62, 0xFFFFFFFFFFFFFFFFull));   // the largest argument still in range
    PM(a, XE(16383 + 62, 0xC000000000000000ull));
    PM(a, EF(1e18f)); PM(a, EF(9e18f));
    PM(a, P2(63)); PM(a, P2(64)); PM(a, EF(1e30f)); // out of range: C2 = 1, the operand stays
    PM(a, FB(0x7F7FFFFF)); PM(a, DB(0x7FEFFFFFFFFFFFFFull)); PM(a, X_MAX);
    PM(a, X_INF); PM(a, X_QNAN); PM(a, X_SNAN); PM(a, XE(0x7FFF, 0xC000000000001234ull));

    // --- fpatan: y and x from the same list ---
    auto& t = g_spAtan;
    PM(t, X_ZERO); PM(t, X_ONE); PM(t, ED(0.5)); PM(t, ED(2.0)); PM(t, EF(1e-30f)); PM(t, EF(1e30f));
    PM(t, EF(1e-5f)); PM(t, ED(1000.0)); PM(t, X_INF); PM(t, X_DENMIN); PM(t, FB(1)); PM(t, X_PI);
    PM(t, ED(1.7320508075688772)); PM(t, ED(0.57735026918962573)); PM(t, FB(0x7F7FFFFF)); PM(t, X_MAX);
    P(t, X_QNAN); P(t, X_SNAN);

    // --- fyl2x ---
    auto& yy = g_spYl2xY;
    PM(yy, X_ZERO); PM(yy, X_ONE); PM(yy, ED(0.5)); PM(yy, ED(2.0)); PM(yy, ED(3.0)); PM(yy, X_LG2); PM(yy, X_LN2);
    PM(yy, ED(1.0 / 3)); PM(yy, ED(10.0)); PM(yy, EF(1e-30f)); PM(yy, EF(1e30f)); PM(yy, X_DENMIN); PM(yy, X_INF);
    P(yy, X_QNAN);
    auto& yx = g_spYl2xX;
    for (double d : { 1.0, 2.0, 4.0, 8.0, 0.5, 0.25, 10.0, 100.0, 1000.0, 3.0, 5.0, 7.0, 2.718281828459045,
                      1.4142135623730951, 65536.0, 4294967296.0 }) P(yx, ED(d));
    P(yx, FB(0x3F800001)); P(yx, FB(0x3F7FFFFF)); P(yx, DB(0x3FF0000000000001ull)); P(yx, DB(0x3FEFFFFFFFFFFFFFull));
    P(yx, ext_nudge(X_ONE, 1, true)); P(yx, ext_nudge(X_ONE, 1, false));
    PM(yx, X_ZERO); P(yx, neg(X_ONE)); P(yx, ED(-2.0));
    P(yx, FB(1)); P(yx, DB(1)); P(yx, X_DENMIN); P(yx, X_DENMAX); P(yx, X_MINN);
    P(yx, FB(0x00800000)); P(yx, FB(0x7F7FFFFF)); P(yx, DB(0x7FEFFFFFFFFFFFFFull)); P(yx, X_MAX);
    PM(yx, X_INF); P(yx, X_QNAN); P(yx, X_SNAN); P(yx, EF(1e-30f)); P(yx, EF(1e30f));
    for (int k : { -1000, -64, -16, 16, 64, 1000 }) P(yx, P2(k));

    // --- f2xm1: only |a| <= 1 is defined ---
    auto& m = g_sp2xm1;
    PM(m, X_ZERO); PM(m, X_ONE); PM(m, ED(0.5)); PM(m, ED(0.25)); PM(m, ED(0.75));
    PM(m, X_DENMIN); PM(m, X_DENMAX); PM(m, X_MINN); PM(m, FB(1)); PM(m, DB(1));
    for (int k = 1; k <= 64; k++) PM(m, P2(-k));
    PM(m, FB(0x3F7FFFFF)); PM(m, DB(0x3FEFFFFFFFFFFFFFull)); PM(m, ext_nudge(X_ONE, 1, false));
    PM(m, ext_nudge(P2(-1), 1, true)); PM(m, ext_nudge(P2(-1), 1, false));
    PM(m, ED(1.0 / 3)); PM(m, ED(0.1)); PM(m, EF(1e-30f));

    // --- fscale ---
    auto& ss = g_spScaleS;
    P(ss, X_ZERO);
    for (double d : { 1.0, 2.0, 0.5, 1.5, 0.99999994039535522, 63.0, 64.0, 1023.0, 1024.0, 16382.0, 16383.0,
                      16384.0, 16445.0, 16446.0, 32767.0, 32768.0, 65536.0, 1e10 }) PM(ss, ED(d));
    PM(ss, X_INF); P(ss, X_QNAN); PM(ss, EF(1e-30f)); P(ss, X_DENMIN);
    auto& sx = g_spScaleX;
    PM(sx, X_ZERO); PM(sx, X_ONE); PM(sx, ED(1.5)); P(sx, X_PI); P(sx, ED(0.75));
    P(sx, FB(1)); P(sx, DB(1)); P(sx, X_DENMIN); P(sx, X_DENMAX); P(sx, X_MINN); P(sx, X_MAX);
    P(sx, FB(0x7F7FFFFF)); P(sx, DB(0x0010000000000000ull)); PM(sx, X_INF); P(sx, X_QNAN); P(sx, X_SNAN);
    P(sx, ext_nudge(X_ONE, 1, true));

    // --- fprem: divisor and dividend from the same list ---
    auto& p = g_spPrem;
    PM(p, X_ZERO); PM(p, X_ONE); PM(p, ED(2.0)); PM(p, ED(0.5)); PM(p, ED(3.0)); PM(p, ED(5.0)); PM(p, ED(7.0));
    PM(p, ED(10.0)); PM(p, FB(0x3DCCCCCD)); P(p, FB(PI_F)); P(p, FB(TWO_PI_F)); P(p, ED(PI_D)); P(p, X_PI);
    PM(p, X_INF); P(p, X_QNAN); P(p, X_SNAN); P(p, X_DENMIN); P(p, FB(1)); PM(p, EF(1e-30f)); PM(p, EF(1e30f));
    P(p, FB(0x7F7FFFFF)); P(p, ED(360.0)); P(p, EF(1e6f)); P(p, X_MAX);

    // --- fsqrt ---
    auto& q = g_spSqrt;
    PM(q, X_ZERO); P(q, FB(1)); P(q, FB(0x007FFFFF)); P(q, FB(0x00800000)); P(q, DB(1)); P(q, DB(0x0010000000000000ull));
    P(q, X_DENMIN); P(q, X_DENMAX); P(q, X_MINN);
    for (int k = 1; k <= 128; k++) { P(q, ED((double)k)); P(q, ED((double)(k * k))); }
    for (int k = -64; k <= 64; k++) P(q, P2(k));
    P(q, ED(0.25)); P(q, ED(0.5)); P(q, EF(1e-30f)); P(q, EF(1e30f));
    P(q, FB(0x7F7FFFFF)); P(q, DB(0x7FEFFFFFFFFFFFFFull)); P(q, X_MAX); PM(q, X_INF);
    P(q, neg(X_ONE)); P(q, ED(-4.0)); P(q, X_QNAN); P(q, X_SNAN);
    P(q, FB(0x3F800001)); P(q, FB(0x3F7FFFFF)); P(q, DB(0x3FF0000000000001ull)); P(q, DB(0x3FEFFFFFFFFFFFFFull));
    P(q, ext_nudge(X_ONE, 1, true)); P(q, ext_nudge(X_ONE, 1, false));

    // --- pow chain: positive normal base, finite exponent, result inside the double range ---
    for (double d : { 1.0, 2.0, 4.0, 8.0, 0.5, 0.25, 10.0, 0.1, 3.0, 1.5, 100.0, 1e-3, 2.718281828459045,
                      1.4142135623730951, 0.9, 1.1, 7.0, 255.0, 1000.0, 0.01 }) P(g_spPowX, ED(d));
    P(g_spPowX, DB(0x3FF0000000000001ull)); P(g_spPowX, DB(0x3FEFFFFFFFFFFFFFull));
    P(g_spPowX, FB(0x3F800001)); P(g_spPowX, FB(0x3F7FFFFF));
    for (double d : { 0.0, 1.0, 2.0, 3.0, 4.0, 0.5, -1.0, -2.0, 1.0 / 3, 10.0, -10.0, 0.1, 100.0, 1.5, 2.5, -0.5,
                      2.2, 1.0 / 2.2 }) P(g_spPowY, ED(d));
}

static Ext nudge_pick(const std::vector<Ext>& L, u64 r)
{
    static const int sh[3] = { 0, 11, 40 };          // an ulp of the 80-bit, the double, the float format
    Ext e = L[(size_t)(r % L.size())];
    u64 delta = (u64)(1 + ((r >> 24) & 7)) << sh[(r >> 28) % 3];
    return ext_nudge(e, delta, ((r >> 32) & 1) != 0);
}
static Ext edge1(const std::vector<Ext>& L, u32 li, u64 r)
{
    return li < L.size() ? L[li] : nudge_pick(L, r);
}
static void edge2(const std::vector<Ext>& LA, const std::vector<Ext>& LB, u32 li, u64 r1, u64 r2, Arg& o)
{
    if (li < LA.size() * LB.size()) { o.a = LA[li / LB.size()]; o.b = LB[li % LB.size()]; }
    else { o.a = nudge_pick(LA, r1); o.b = nudge_pick(LB, r2); }
}

static const double kCommonExp[16] = { 2, 3, 4, 0.5, 1.5, 2.5, 1.0 / 3, 2.0 / 3, 0.25, 0.75, -1, -2, -0.5, 2.2,
                                       1.0 / 2.2, 10 };

static void gen_angle(u32 cls, u32 cb, const Gen& g, Arg* out)
{
    for (u32 j = 0; j < kBlockSize; j++) {
        u32 li = cb * kBlockSize + j;
        u64 r0 = g.r(j, 0), r1 = g.r(j, 1), rk = g.r(j, 7);
        Ext e = X_ZERO;
        switch (cls) {
        case 0: e = edge1(g_spAngle, li, r0); break;
        case 1: break;                                                   // filled below
        case 2: e = EF(unif(r0, 0.0, TWO_PI_D)); break;
        case 3: e = EF(unif(r0, -4.0 * TWO_PI_D, 4.0 * TWO_PI_D)); break;
        case 4: {                                                        // quarter degrees in [-720, 720] -> radians
            double deg = (double)((int)(rk % 5761) - 2880) * 0.25;
            if (li & 1) e = EF((float)(deg * 0.017453292519943295));
            else e = EF((float)((double)(float)deg * (double)f32_bits(0x3C8EFA35)));
        } break;
        case 5: {                                                        // hard for the reduction: next to k * pi/2
            u32 k = (rk & 1) ? 1 + (u32)((rk >> 8) % 64) : 1 + (u32)((rk >> 8) % 1000000);
            int d = (int)((rk >> 40) % 7) - 3;
            double v = (double)k * HALF_PI_D;
            switch (li % 5) {
            case 0: e = EF((float)v); break;
            case 1: e = FB(bits_f32((float)v) + (u32)d); break;
            case 2: e = ED(v); break;
            case 3: e = DB(bits_f64(v) + (u64)(long long)d); break;
            case 4: e = EF((float)((double)k * (double)f32_bits(HALF_PI_F))); break;
            }
            if ((rk >> 50) & 1) e = neg(e);
        } break;
        case 6: e = ED(uni(r0, -TWO_PI_D, TWO_PI_D)); break;
        case 7: e = XR(r0, r1, -6, 2); break;
        case 8: e = (li & 3) ? FR(r0, -60, -3) : DR(r0, r1, -200, -3); break;
        case 9: e = (li & 1) ? FR(r0, 3, 62) : ((li & 2) ? DR(r0, r1, 3, 62) : XR(r0, r1, 3, 62)); break;
        }
        out[j].a = e;
    }
    if (cls == 1) {
        // Game.exe 0x00487805..0x004878C1: four float phases, each "p += step; if (p > 2pi) p -= 2pi", the sum
        // kept in 53 bits and stored as float; fcos / fsin at 0x004878EE..0x00487922 take these floats.
        static const u32 steps[4] = { 0x3DCCCCCD, 0x3D9C5825, 0x3DFC5586, 0x3D3A3444 };   // 0.1, 0.07634, 0.12321, 0.04546
        double step = (double)f32_bits(steps[cb & 3]);
        double twopi = (double)f32_bits(TWO_PI_F);
        float a = unif(g.r(0, 0), 0.0, TWO_PI_D);
        for (u32 j = 0; j < kBlockSize; j++) {
            double s = (double)a + step;
            a = (s > twopi) ? (float)(s - twopi) : (float)s;
            out[j].a = EF(a);
        }
    }
}

static void gen_atan(u32 cls, u32 cb, const Gen& g, Arg* out)       // a = y (st1), b = x (st0)
{
    for (u32 j = 0; j < kBlockSize; j++) {
        u32 li = cb * kBlockSize + j;
        u64 r0 = g.r(j, 0), r1 = g.r(j, 1), r2 = g.r(j, 2), r3 = g.r(j, 3), rk = g.r(j, 7);
        Arg& o = out[j];
        switch (cls) {
        case 0: edge2(g_spAtan, g_spAtan, li, r0, r1, o); break;
        case 1: {
            // Game.exe 0x005FCA90: cross (0x005FC680, 53 bits) / dot stored as float (0x005FC660), then
            // fld1, fpatan at 0x005FCB6E: atan(quotient / 1).
            double y;
            if (li & 1) {
                float f1 = unif(r0, -2000, 2000), f2 = unif(r1, -2000, 2000);
                if (f2 == 0) f2 = 1;
                y = (double)f1 / (double)f2;
            } else {
                float a = unif(r0, -1000, 1000), b = unif(r1, -1000, 1000);
                float c = unif(r2, -1000, 1000), d = unif(r3, -1000, 1000);
                double cross = (double)a * (double)d - (double)b * (double)c;
                float dot = (float)((double)a * (double)c + (double)b * (double)d);
                y = (dot != 0) ? cross / (double)dot : cross;
            }
            o.a = ED(y); o.b = X_ONE;
        } break;
        case 2: {
            // Game.exe _CIacos 0x006432E0 (called from 0x004A682D): fpatan(sqrt((1 + x) * (1 - x)), x) at
            // 0x00643326, for |x| < 1; the square root is IEEE, so the pair is the same on every PC.
            double x = 0;
            switch (li % 5) {
            case 0: x = (double)unif(r0, -1, 1); break;
            case 1: {
                float f = 1.0f - (float)((double)(1 + (rk >> 20) % 65536) * 0x1p-24);
                x = (rk & 1) ? -(double)f : (double)f;
            } break;
            case 2: {                                                    // the dot of two normalised float vectors
                float a = unif(r0, -1000, 1000), b = unif(r1, -1000, 1000);
                float c = unif(r2, -1000, 1000), d = unif(r3, -1000, 1000);
                double la = sse_sqrt((double)a * a + (double)b * b), lc = sse_sqrt((double)c * c + (double)d * d);
                if (la == 0) la = 1;
                if (lc == 0) lc = 1;
                float ax = (float)(a / la), ay = (float)(b / la), cx = (float)(c / lc), cy = (float)(d / lc);
                x = (double)ax * (double)cx + (double)ay * (double)cy;
            } break;
            case 3: {                                                    // a length below 1 (Game.exe 0x005FC6A0)
                float a = unif(r0, -0.7, 0.7), b = unif(r1, -0.7, 0.7);
                x = sse_sqrt((double)a * a + (double)b * b);
            } break;
            case 4: x = uni(r0, -1, 1); break;
            }
            if (!(x > -1.0 && x < 1.0)) x = (x < 0) ? -0.99999994039535522 : 0.99999994039535522;
            o.a = ED(sse_sqrt((1.0 + x) * (1.0 - x))); o.b = ED(x);
        } break;
        case 3:
            if (li & 3) { o.a = EF(unif(r0, -2000, 2000)); o.b = EF(unif(r1, -2000, 2000)); }
            else { o.a = ED((double)((int)(r0 % 4001) - 2000)); o.b = ED((double)((int)(r1 % 4001) - 2000)); }
            break;
        case 4:
            if (li & 1) { o.a = ED(uni(r0, -1000, 1000)); o.b = ED(uni(r1, -1000, 1000)); }
            else { o.a = XR(r0, r1, -10, 10); o.b = XR(r2, r3, -10, 10); }
            break;
        case 5:
            o.a = (rk & 1) ? FR(r0, -60, 60) : DR(r0, r1, -60, 60);
            o.b = (rk & 2) ? FR(r2, -60, 60) : DR(r2, r3, -60, 60);
            break;
        }
    }
}

static double pow_base(u64 r, u64 rk)
{
    double x = 0;
    switch (rk & 3) {
    case 0: x = (double)unif(r, 0, 1); break;
    case 1: x = (double)unif(r, 0, 100); break;
    case 2: x = (double)unif(r, 0, 2000); break;
    case 3: x = uni(r, 0, 10); break;
    }
    return (x > 0) ? x : 0.5;
}

static void gen_yl2x(u32 cls, u32 cb, const Gen& g, Arg* out)       // a = y (st1), b = x (st0)
{
    for (u32 j = 0; j < kBlockSize; j++) {
        u32 li = cb * kBlockSize + j;
        u64 r0 = g.r(j, 0), r1 = g.r(j, 1), r2 = g.r(j, 2), r3 = g.r(j, 3), rk = g.r(j, 7);
        Arg& o = out[j];
        switch (cls) {
        case 0: edge2(g_spYl2xY, g_spYl2xX, li, r0, r1, o); break;
        case 1: {
            // Game.exe 0x00506476: fldlg2, fild qword (a 32-bit count), fyl2x
            u32 n = (li < 65536) ? li + 1 : (u32)(r0 >> 20);
            if (n == 0) n = 1;
            o.a = X_LG2; o.b = ED((double)n);
        } break;
        case 2: {
            // Game.exe _CIpow 0x00643052: fyl2x(exponent, base rounded to double) at 0x0064309F
            double y = 0;
            switch (li & 3) {
            case 0: y = kCommonExp[(li >> 2) & 15]; break;
            case 1: y = (double)unif(r0, -8, 8); break;
            case 2: y = (double)unif(r0, 0, 4); break;
            case 3: y = uni(r0, -8, 8); break;
            }
            o.a = ED(y); o.b = ED(pow_base(r1, rk));
        } break;
        case 3: {
            float f = unif(r0, 0, 1e6);
            if (!(f > 0)) f = 1.0f;
            o.a = (li & 1) ? X_ONE : X_LN2;
            o.b = (rk & 1) ? EF(f) : pos(FR(r0, -30, 30));
        } break;
        case 4: {
            u32 k = 1 + (u32)((rk >> 20) % 512);
            bool up = ((rk >> 8) & 1) != 0;
            switch (li & 3) {
            case 0: o.b = FB(up ? 0x3F800000 + k : 0x3F800000 - k); break;
            case 1: o.b = DB(up ? 0x3FF0000000000000ull + k : 0x3FF0000000000000ull - k); break;
            case 2: o.b = ext_nudge(X_ONE, k, up); break;
            case 3: o.b = ED(1.0 + (double)unif(r0, -0.1, 0.1)); break;
            }
            switch ((rk >> 12) & 3) {
            case 0: o.a = X_ONE; break;
            case 1: o.a = X_LN2; break;
            case 2: o.a = X_LG2; break;
            case 3: o.a = EF(unif(r1, -8, 8)); break;
            }
        } break;
        case 5:
            if (li & 1) { o.b = pos(DR(r0, r1, -1000, 1000)); o.a = ED(uni(r2, -1024, 1024)); }
            else { o.b = pos(XR(r0, r1, -16000, 16000)); o.a = XR(r2, r3, -10, 10); }
            break;
        }
    }
}

static void gen_2xm1(u32 cls, u32 cb, const Gen& g, Arg* out)
{
    for (u32 j = 0; j < kBlockSize; j++) {
        u32 li = cb * kBlockSize + j;
        u64 r0 = g.r(j, 0), r1 = g.r(j, 1);
        Ext e = X_ZERO;
        switch (cls) {
        case 0:
            e = edge1(g_sp2xm1, li, r0);
            if ((e.se & 0x7FFF) > 0x3FFF || ((e.se & 0x7FFF) == 0x3FFF && e.m != kMsb)) e = XE((e.se & 0x8000) | 0x3FFF, kMsb);
            break;
        case 1: e = ED(uni(r0, -0.5, 0.5)); break;       // the CRT routine 0x006479E0 feeds f2xm1 with t - rint(t), 53 bits
        case 2: e = XR(r0, r1, -12, -2); break;
        case 3: e = (li % 3 == 0) ? EF(unif(r0, -1, 1)) : ((li % 3 == 1) ? ED(uni(r0, -1, 1)) : XR(r0, r1, -10, -1)); break;
        case 4: e = (li % 3 == 0) ? FR(r0, -70, -2) : ((li % 3 == 1) ? DR(r0, r1, -70, -2) : XR(r0, r1, -70, -2)); break;
        }
        out[j].a = e;
    }
}

static void gen_scale(u32 cls, u32 cb, const Gen& g, Arg* out)      // a = scale (st1), b = value (st0)
{
    for (u32 j = 0; j < kBlockSize; j++) {
        u32 li = cb * kBlockSize + j;
        u64 r0 = g.r(j, 0), r1 = g.r(j, 1), r2 = g.r(j, 2), rk = g.r(j, 7);
        Arg& o = out[j];
        switch (cls) {
        case 0: edge2(g_spScaleS, g_spScaleX, li, r0, r1, o); break;
        case 1: {                                        // as in the CRT routine 0x006479E0: 2^frac (53 bits) scaled by an integer
            int s = (rk & 3) ? (int)((rk >> 8) % 129) - 64 : (int)((rk >> 8) % 2101) - 1050;
            o.a = ED((double)s); o.b = ED(uni(r0, 0.70710678118654752, 1.4142135623730951));
        } break;
        case 2:
            o.b = (li % 3 == 0) ? FR(r0, -100, 100) : ((li % 3 == 1) ? DR(r0, r1, -100, 100) : XR(r0, r1, -100, 100));
            o.a = (rk & 1) ? ED((double)((int)((rk >> 8) % 601) - 300)) : EF(unif(r2, -40, 40));
            break;
        case 3: {                                        // results that are denormal or overflow
            int e = -16382 + (int)((r1 >> 8) % 32766);
            int target = (rk & 1) ? -16460 + (int)((rk >> 8) % 91) : 16370 + (int)((rk >> 8) % 21);
            o.b = XE(((u32)(r1 & 1) << 15) | (u32)(16383 + e), r0 | kMsb);
            o.a = ED((double)(target - e));
        } break;
        }
    }
}

static void gen_prem(u32 cls, u32 cb, const Gen& g, Arg* out)       // a = divisor (st1), b = dividend (st0)
{
    for (u32 j = 0; j < kBlockSize; j++) {
        u32 li = cb * kBlockSize + j;
        u64 r0 = g.r(j, 0), r1 = g.r(j, 1), r2 = g.r(j, 2), r3 = g.r(j, 3), rk = g.r(j, 7);
        Arg& o = out[j];
        switch (cls) {
        case 0: edge2(g_spPrem, g_spPrem, li, r0, r1, o); break;
        case 1:
            o.b = EF(unif(r0, -1000, 1000));
            switch (li & 7) {
            case 0: o.a = FB(TWO_PI_F); break;
            case 1: o.a = FB(PI_F); break;
            case 2: o.a = FB(HALF_PI_F); break;
            case 3: o.a = ED(TWO_PI_D); break;
            case 4: o.a = ED(360.0); break;
            case 5: o.a = X_ONE; break;
            case 6: o.a = FB(0x3DCCCCCD); break;
            case 7: o.a = ED(180.0); break;
            }
            break;
        case 2: {
            float d = unif(r1, 0, 1000);
            if (!(d > 0)) d = 1.0f;
            o.b = (rk & 1) ? EF(unif(r0, -1e6, 1e6)) : FR(r0, -20, 40);
            o.a = EF(d);
        } break;
        case 3: {
            int eb = -20 + (int)((rk >> 8) % 61);
            int ea = eb - 60 + (int)((rk >> 20) % 65);
            if (li & 1) { o.b = DR(r0, r1, eb, eb); o.a = pos(DR(r2, r3, ea, ea)); }
            else { o.b = XR(r0, r1, eb, eb); o.a = pos(XR(r2, r3, ea, ea)); }
        } break;
        case 4: o.b = XR(r0, r1, 0, 3000); o.a = pos(XR(r2, r3, -3000, 0)); break;
        }
    }
}

static void gen_sqrt(u32 cls, u32 cb, const Gen& g, Arg* out)
{
    for (u32 j = 0; j < kBlockSize; j++) {
        u32 li = cb * kBlockSize + j;
        u64 r0 = g.r(j, 0), r1 = g.r(j, 1), r2 = g.r(j, 2), rk = g.r(j, 7);
        Ext e = X_ZERO;
        switch (cls) {
        case 0: e = edge1(g_spSqrt, li, r0); break;
        case 1: {                                        // a vector length as the game computes it: x*x + y*y in 53 bits
            float a = unif(r0, -2000, 2000), b = unif(r1, -2000, 2000), c = unif(r2, -2000, 2000);
            double s = (double)a * (double)a + (double)b * (double)b;
            if ((rk & 3) == 0) s = s + (double)c * (double)c;
            e = ED(s);
        } break;
        case 2: e = (li & 1) ? EF(unif(r0, 0, 4e6)) : pos(FR(r0, -40, 40)); break;
        case 3: e = (li & 1) ? pos(DR(r0, r1, -300, 300)) : pos(XR(r0, r1, -5000, 5000)); break;
        }
        out[j].a = e;
    }
}

static void gen_pow(u32 cls, u32 cb, const Gen& g, Arg* out)        // a = exponent, b = base (a positive double)
{
    for (u32 j = 0; j < kBlockSize; j++) {
        u32 li = cb * kBlockSize + j;
        u64 r0 = g.r(j, 0), r1 = g.r(j, 1), rk = g.r(j, 7);
        Arg& o = out[j];
        switch (cls) {
        case 0:
            if (li < g_spPowX.size() * g_spPowY.size()) {
                o.b = g_spPowX[li / g_spPowY.size()]; o.a = g_spPowY[li % g_spPowY.size()];
            } else {
                o.b = ED((double)unif(r0, 0.01, 100)); o.a = ED((double)((int)(rk % 21) - 10));
            }
            break;
        case 1: o.b = ED(pow_base(r0, rk)); o.a = ED(kCommonExp[(rk >> 4) & 15]); break;
        case 2: o.b = ED(pow_base(r0, rk)); o.a = ED((double)unif(r1, -8, 8)); break;
        case 3: { double x = uni(r0, 0, 10); o.b = ED(x > 0 ? x : 0.5); o.a = ED(uni(r1, -8, 8)); } break;
        }
    }
}

static void gen_block(u32 set, u32 block, Arg* out)
{
    memset(out, 0, sizeof(Arg) * kBlockSize);
    u32 cls = 0, cb = 0;
    locate_class(set, block, cls, cb);
    Gen g = { set, block * kBlockSize };
    switch (set) {
    case SET_ANGLE: gen_angle(cls, cb, g, out); break;
    case SET_ATAN:  gen_atan(cls, cb, g, out); break;
    case SET_YL2X:  gen_yl2x(cls, cb, g, out); break;
    case SET_2XM1:  gen_2xm1(cls, cb, g, out); break;
    case SET_SCALE: gen_scale(cls, cb, g, out); break;
    case SET_PREM:  gen_prem(cls, cb, g, out); break;
    case SET_SQRT:  gen_sqrt(cls, cb, g, out); break;
    case SET_POW:   gen_pow(cls, cb, g, out); break;
    }
}

// ------------------------------------------------------------------------------------------------------------
//  Hashes
//   total: FNV-1a 64 over the result bytes of all arguments in order (ext80: 10 bytes, double: 8, float: 4)
//   block: two sums modulo the prime 4294967291 over g = FNV-1a 32 of one result:
//          S0 = sum g_j, S1 = sum (j + 1) * g_j   (j = position in the block)
//          Equal blocks give equal sums. When exactly one result differs, (S1b - S1a) / (S0b - S0a) is j + 1.
// ------------------------------------------------------------------------------------------------------------

static const u64 kFnv64Init = 0xCBF29CE484222325ull;
static const u32 kPrime = 4294967291u;

static inline u64 fnv64(u64 h, const void* data, size_t n)
{
    const u8* p = (const u8*)data;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 0x100000001B3ull; }
    return h;
}
static inline u32 fnv32(const void* data, size_t n)
{
    const u8* p = (const u8*)data;
    u32 h = 0x811C9DC5u;
    for (size_t i = 0; i < n; i++) { h ^= p[i]; h *= 0x01000193u; }
    return h;
}
static u32 mulmod(u32 a, u32 b) { return (u32)(((u64)a * b) % kPrime); }
static u32 powmod(u32 a, u32 e)
{
    u32 r = 1;
    while (e) { if (e & 1) r = mulmod(r, a); a = mulmod(a, a); e >>= 1; }
    return r;
}
// the position (0-based) of the only differing result of a block, or -1 when more than one differs
static int locate_single(u32 a0, u32 a1, u32 b0, u32 b1)
{
    u32 d0 = (u32)(((u64)b0 + kPrime - a0) % kPrime);
    u32 d1 = (u32)(((u64)b1 + kPrime - a1) % kPrime);
    if (d0 == 0) return -1;
    u32 p = mulmod(d1, powmod(d0, kPrime - 2));
    return (p >= 1 && p <= kBlockSize) ? (int)p - 1 : -1;
}

struct BlockSig { u32 s[6]; };                         // ext S0 S1, double S0 S1, float S0 S1
struct Sample { u32 index; Arg a; Res r; };
struct Acc {
    u64 tot[3] = { kFnv64Init, kFnv64Init, kFnv64Init };
    std::vector<BlockSig> blocks;
    std::vector<Sample> samples;
};

static void accumulate(Acc& acc, bool detail, u32 set, u32 block, const Arg* args, const Res* res)
{
    u64 s[6] = { 0, 0, 0, 0, 0, 0 };
    for (u32 j = 0; j < kBlockSize; j++) {
        const Res& r = res[j];
        acc.tot[0] = fnv64(acc.tot[0], &r.e, 10);
        acc.tot[1] = fnv64(acc.tot[1], &r.d, 8);
        acc.tot[2] = fnv64(acc.tot[2], &r.f, 4);
        if (detail) {
            u32 ge = fnv32(&r.e, 10) % kPrime, gd = fnv32(&r.d, 8) % kPrime, gf = fnv32(&r.f, 4) % kPrime;
            s[0] += ge; s[1] += (u64)(j + 1) * ge;
            s[2] += gd; s[3] += (u64)(j + 1) * gd;
            s[4] += gf; s[5] += (u64)(j + 1) * gf;
        }
    }
    u32 cls = 0, cb = 0;
    locate_class(set, block, cls, cb);
    if (cb == 0)
        for (u32 j = 0; j < kSamples; j++) acc.samples.push_back({ block * kBlockSize + j, args[j], res[j] });
    if (!detail) return;
    BlockSig b;
    for (int i = 0; i < 6; i++) b.s[i] = (u32)(s[i] % kPrime);
    acc.blocks.push_back(b);
}

// ------------------------------------------------------------------------------------------------------------
//  Text helpers
// ------------------------------------------------------------------------------------------------------------

static void appendf(std::string& s, const char* fmt, ...)
{
    char buf[1024];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof(buf), fmt, ap);
    va_end(ap);
    s += buf;
}
static std::string ext_str(const Ext& e)
{
    char b[32];
    sprintf(b, "%04X:%016llX", (unsigned)e.se, e.m);
    return b;
}
static std::string utf8(const std::wstring& w)
{
    if (w.empty()) return std::string();
    int n = WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), nullptr, 0, nullptr, nullptr);
    std::string s((size_t)n, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.c_str(), (int)w.size(), &s[0], n, nullptr, nullptr);
    return s;
}
static std::string narrow(const std::wstring& w)
{
    std::string s;
    for (wchar_t c : w) s += (c < 128) ? (char)c : '?';
    return s;
}
static std::wstring exe_dir()
{
    wchar_t buf[MAX_PATH * 4];
    DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
    std::wstring p(buf, n);
    size_t k = p.find_last_of(L"\\/");
    return (k == std::wstring::npos) ? L"." : p.substr(0, k);
}
static bool write_file(const std::wstring& path, const std::string& text)
{
    FILE* f = _wfopen(path.c_str(), L"wb");
    if (!f) return false;
    bool ok = fwrite(text.data(), 1, text.size(), f) == text.size();
    return fclose(f) == 0 && ok;
}
static bool read_lines(const std::wstring& path, std::vector<std::string>& lines)
{
    FILE* f = _wfopen(path.c_str(), L"rb");
    if (!f) return false;
    std::string all;
    char buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) all.append(buf, n);
    fclose(f);
    size_t i = (all.size() >= 3 && (u8)all[0] == 0xEF && (u8)all[1] == 0xBB && (u8)all[2] == 0xBF) ? 3 : 0;
    while (i < all.size()) {
        size_t e = all.find('\n', i);
        if (e == std::string::npos) e = all.size();
        size_t t = e;
        while (t > i && (all[t - 1] == '\r' || all[t - 1] == ' ')) t--;
        lines.push_back(all.substr(i, t - i));
        i = e + 1;
    }
    return true;
}
static std::vector<std::string> split_ws(const std::string& s)
{
    std::vector<std::string> v;
    size_t i = 0;
    while (i < s.size()) {
        while (i < s.size() && s[i] == ' ') i++;
        size_t e = i;
        while (e < s.size() && s[e] != ' ') e++;
        if (e > i) v.push_back(s.substr(i, e - i));
        i = e;
    }
    return v;
}
static std::string kv(const std::vector<std::string>& toks, const char* key)
{
    size_t n = strlen(key);
    for (const auto& t : toks)
        if (t.size() > n && t[n] == '=' && t.compare(0, n, key) == 0) return t.substr(n + 1);
    return std::string();
}

// ------------------------------------------------------------------------------------------------------------
//  Processor
// ------------------------------------------------------------------------------------------------------------

struct CpuInfo { std::string vendor, brand; u32 sig = 0, family = 0, model = 0, stepping = 0; bool hybrid = false; };
static CpuInfo cpu_info()
{
    CpuInfo c;
    int r[4];
    __cpuid(r, 0);
    int maxLeaf = r[0];
    char v[13];
    memcpy(v, &r[1], 4); memcpy(v + 4, &r[3], 4); memcpy(v + 8, &r[2], 4); v[12] = 0;
    c.vendor = v;
    __cpuid(r, 1);
    c.sig = (u32)r[0];
    u32 fam = (c.sig >> 8) & 0xF, mod = (c.sig >> 4) & 0xF;
    c.family = fam + (fam == 0xF ? (c.sig >> 20) & 0xFF : 0);
    c.model = mod | ((fam == 6 || fam == 0xF) ? ((c.sig >> 16) & 0xF) << 4 : 0);
    c.stepping = c.sig & 0xF;
    if (maxLeaf >= 7) { __cpuidex(r, 7, 0); c.hybrid = ((u32)r[3] >> 15) & 1; }
    __cpuid(r, (int)0x80000000);
    if ((u32)r[0] >= 0x80000004u) {
        char b[49];
        for (int i = 0; i < 3; i++) { __cpuid(r, (int)(0x80000002u + i)); memcpy(b + 16 * i, r, 16); }
        b[48] = 0;
        const char* p = b;
        while (*p == ' ') p++;
        c.brand = p;
        while (!c.brand.empty() && c.brand.back() == ' ') c.brand.pop_back();
    }
    return c;
}
static u32 cpu_core_type()          // CPUID 1A: 0x40 = performance core, 0x20 = efficient core; 0 = not reported
{
    int r[4];
    __cpuid(r, 0);
    if (r[0] < 0x1A) return 0;
    __cpuidex(r, 0x1A, 0);
    return (u32)r[0] >> 24;
}
static u32 native_machine()
{
    typedef BOOL(WINAPI* Fn)(HANDLE, USHORT*, USHORT*);
    Fn fn = (Fn)(void*)GetProcAddress(GetModuleHandleW(L"kernel32.dll"), "IsWow64Process2");
    USHORT proc = 0, native = 0;
    if (fn && fn(GetCurrentProcess(), &proc, &native)) return native;
    return 0;
}

// One logical processor of every kind of core. On a hybrid processor (performance + efficient cores) the two
// kinds may run different microcode for the same instruction, so each kind is measured, with the thread pinned.
struct CoreSel { int id; int eff; int group; int bit; };
static std::vector<CoreSel> pick_cores(const std::vector<int>& forced)
{
    std::vector<CoreSel> v;
    if (!forced.empty()) {
        for (size_t i = 0; i < forced.size(); i++) v.push_back({ (int)i, -1, 0, forced[i] });
        return v;
    }
    DWORD len = 0;
    GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &len);
    if (len) {
        std::vector<u8> buf(len);
        if (GetLogicalProcessorInformationEx(RelationProcessorCore, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)buf.data(), &len)) {
            std::map<int, CoreSel, std::greater<int>> byEff;       // the fastest kind first
            for (DWORD off = 0; off < len;) {
                auto* p = (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)(buf.data() + off);
                if (p->Relationship == RelationProcessorCore && p->Processor.GroupCount >= 1) {
                    int eff = p->Processor.EfficiencyClass;
                    KAFFINITY mask = p->Processor.GroupMask[0].Mask;
                    if (mask && !byEff.count(eff)) {
                        int bit = 0;
                        while (!((mask >> bit) & 1)) bit++;
                        byEff[eff] = { 0, eff, (int)p->Processor.GroupMask[0].Group, bit };
                    }
                }
                if (p->Size == 0) break;
                off += p->Size;
            }
            for (auto& e : byEff) { e.second.id = (int)v.size(); v.push_back(e.second); }
        }
    }
    if (v.empty()) v.push_back({ 0, -1, 0, -1 });
    return v;
}
static bool pin_to(const CoreSel& c)
{
    if (c.bit < 0) return false;
    GROUP_AFFINITY ga;
    memset(&ga, 0, sizeof(ga));
    ga.Group = (WORD)c.group;
    ga.Mask = (KAFFINITY)1 << c.bit;
    if (!SetThreadGroupAffinity(GetCurrentThread(), &ga, nullptr)) return false;
    Sleep(0);
    return true;
}

// ------------------------------------------------------------------------------------------------------------
//  run
// ------------------------------------------------------------------------------------------------------------

struct Opts {
    bool nopause = false;
    std::vector<int> cpus;          // --cpus=0,5 : measure these logical processors instead of one per kind of core
    std::wstring out;               // --out=path
    int flipOp = -1;                // --flip=op:index[:count[:edf]] : test aid, flips the lowest bit of results
    u32 flipIndex = 0, flipCount = 1;
    std::string flipWhat = "e";
    u32 cw = kGameCw;               // --cw=XXXX (dump)
};

struct CwDef { u16 cw; const char* label; };

static int op_by_name(const std::string& n)
{
    for (int i = 0; i < OP_COUNT; i++) if (n == kOps[i].name) return i;
    return -1;
}
static void apply_flip(const Opts& o, int op, u32 block, Res* res)
{
    if (o.flipOp != op) return;
    for (u32 j = 0; j < kBlockSize; j++) {
        u32 idx = block * kBlockSize + j;
        if (idx < o.flipIndex || idx - o.flipIndex >= o.flipCount) continue;
        if (o.flipWhat.find('e') != std::string::npos) res[j].e.m ^= 1;
        if (o.flipWhat.find('d') != std::string::npos) res[j].d ^= 1;
        if (o.flipWhat.find('f') != std::string::npos) res[j].f ^= 1;
    }
}
static std::string sample_line(u32 index, int nargs, const Arg& a, const Res& r)
{
    std::string s;
    appendf(s, "%u a=%s b=%s e=%s d=%016llX f=%08X", index, ext_str(a.a).c_str(),
            nargs == 2 ? ext_str(a.b).c_str() : "-", ext_str(r.e).c_str(), r.d, r.f);
    appendf(s, " ; a~%.17g", ext_to_double(&a.a));
    if (nargs == 2) appendf(s, " b~%.17g", ext_to_double(&a.b));
    appendf(s, " r~%.17g", f64_bits(r.d));
    return s;
}

static int do_run(const Opts& opts)
{
    const u16 startCw = x87_get_cw();
    std::vector<CwDef> cws = {
        { kGameCw, "game: 53-bit precision, round to nearest (also the default of Windows and of this program)" },
        { 0x007F, "24-bit precision (a Direct3D 9 wrapper may leave it) - for information" },
        { 0x037F, "64-bit precision (the state after FINIT) - for information" },
    };
    bool known = false;
    for (auto& c : cws) known = known || c.cw == startCw;
    if (!known) cws.push_back({ startCw, "the control word this program started with (CRT default) - for information" });

    CpuInfo cpu = cpu_info();
    std::vector<CoreSel> cores = pick_cores(opts.cpus);
    std::wstring outPath = opts.out.empty() ? exe_dir() + L"\\x87table_result.txt" : opts.out;

    printf("x87table %s - test zgodności obliczeń procesora (co-op, Robin Hood: Legenda Sherwood)\n", X87TABLE_VERSION);
    printf("Program niczego nie instaluje i nie łączy się z siecią. Liczy tabelę wyników\n");
    printf("procesora i zapisuje ją w pliku tekstowym obok programu.\n\n");
    printf("Procesor: %s\n", cpu.brand.empty() ? cpu.vendor.c_str() : cpu.brand.c_str());
    printf("Liczenie (zwykle kilkanaście sekund, najwyżej około minuty)...\n");
    fflush(stdout);

    ULONGLONG t0 = GetTickCount64();
    const size_t nCw = cws.size();
    std::vector<Acc> acc(cores.size() * OP_COUNT * nCw);
    auto at = [&](size_t core, int op, size_t cw) -> Acc& { return acc[(core * OP_COUNT + op) * nCw + cw]; };
    std::vector<Ext> consts(cores.size() * nCw * 5);
    std::vector<u32> coreType(cores.size(), 0);
    std::vector<int> coreRanOn(cores.size(), -1);
    u64 setHash[SET_COUNT];
    for (auto& h : setHash) h = kFnv64Init;

    static Arg args[kBlockSize];
    static Res res[kBlockSize];
    GROUP_AFFINITY oldAff;
    memset(&oldAff, 0, sizeof(oldAff));
    bool haveOld = GetThreadGroupAffinity(GetCurrentThread(), &oldAff) != 0;

    for (size_t ci = 0; ci < cores.size(); ci++) {
        bool pinned = pin_to(cores[ci]);
        coreType[ci] = cpu_core_type();
        coreRanOn[ci] = pinned ? (int)GetCurrentProcessorNumber() : -1;
        printf("  rdzeń %u z %u: ", (unsigned)(ci + 1), (unsigned)cores.size());
        fflush(stdout);
        for (size_t wi = 0; wi < nCw; wi++) x87_consts(&consts[(ci * nCw + wi) * 5], cws[wi].cw);
        for (u32 set = 0; set < SET_COUNT; set++) {
            for (u32 block = 0; block < kBlocks; block++) {
                gen_block(set, block, args);
                if (ci == 0)
                    for (u32 j = 0; j < kBlockSize; j++) {
                        setHash[set] = fnv64(setHash[set], &args[j].a, 10);
                        setHash[set] = fnv64(setHash[set], &args[j].b, 10);
                    }
                for (int op = 0; op < OP_COUNT; op++) {
                    if (kOps[op].set != (int)set) continue;
                    for (size_t wi = 0; wi < nCw; wi++) {
                        x87_block(op, args, res, kBlockSize, cws[wi].cw);
                        if (cws[wi].cw == kGameCw) apply_flip(opts, op, block, res);
                        accumulate(at(ci, op, wi), cws[wi].cw == kGameCw, set, block, args, res);
                    }
                }
            }
            printf(".");
            fflush(stdout);
        }
        printf(" ok\n");
    }
    if (haveOld) SetThreadGroupAffinity(GetCurrentThread(), &oldAff, nullptr);
    double secs = (double)(GetTickCount64() - t0) / 1000.0;

    // ---- the result file ----
    std::string o;
    appendf(o, "x87table result format=%d\r\n", FORMAT_VERSION);
    appendf(o, "program = x87table %s\r\n", X87TABLE_VERSION);
    appendf(o, "cpu.vendor = %s\r\n", cpu.vendor.c_str());
    appendf(o, "cpu.brand = %s\r\n", cpu.brand.c_str());
    appendf(o, "cpu.signature = %08X (family %u, model %u, stepping %u)\r\n", cpu.sig, cpu.family, cpu.model, cpu.stepping);
    appendf(o, "cpu.hybrid = %d\r\n", cpu.hybrid ? 1 : 0);
    appendf(o, "cpu.cores.measured = %u\r\n", (unsigned)cores.size());
    appendf(o, "os.native.machine = %04X\r\n", native_machine());
    appendf(o, "cw.startup = %04X\r\n", (unsigned)startCw);
    appendf(o, "cw.game = %04X\r\n", (unsigned)kGameCw);
    appendf(o, "args.count = %u\r\n", kArgs);
    appendf(o, "args.block = %u\r\n", kBlockSize);
    o += "# total: FNV-1a 64 over the results of all arguments in order (ext = 80-bit, 10 bytes; dbl = stored as\r\n";
    o += "#        double, 8 bytes; flt = stored as float, 4 bytes).\r\n";
    o += "# s:     a sample - index, arguments a b, result e (80-bit) d (double) f (float); after ';' approximations.\r\n";
    o += "# b:     a block of 1024 arguments - for ext, dbl, flt the sums S0 S1 (8 hex digits each) modulo 4294967291\r\n";
    o += "#        of g = FNV-1a 32 of one result: S0 = sum g, S1 = sum (position + 1) * g.\r\n";
    o += "# Blocks are written for the control word of the game only. Other control words carry the totals and,\r\n";
    o += "# when their results differ from those under the game's control word, the samples.\r\n";
    o += "\r\n[args]\r\n";
    for (u32 set = 0; set < SET_COUNT; set++) {
        appendf(o, "set name=%s hash=%016llX classes=", kSets[set].name, setHash[set]);
        for (size_t i = 0; i < kSets[set].classes.size(); i++)
            appendf(o, "%s%s:%u", i ? "," : "", kSets[set].classes[i].name, kSets[set].classes[i].blocks);
        o += "\r\n";
    }
    o += "\r\n[ops]\r\n";
    for (int op = 0; op < OP_COUNT; op++) appendf(o, "# %-6s set=%-5s %s\r\n", kOps[op].name, kSets[kOps[op].set].name, kOps[op].what);
    for (size_t wi = 0; wi < nCw; wi++) appendf(o, "# cw %04X %s\r\n", (unsigned)cws[wi].cw, cws[wi].label);

    static const char* constNames[5] = { "fldpi", "fldl2e", "fldl2t", "fldlg2", "fldln2" };
    for (size_t ci = 0; ci < cores.size(); ci++) {
        appendf(o, "\r\n[core id=%d eff=%d group=%d lcpu=%d ran-on=%d coretype=%02X]\r\n", cores[ci].id, cores[ci].eff,
                cores[ci].group, cores[ci].bit, coreRanOn[ci], coreType[ci]);
        for (size_t wi = 0; wi < nCw; wi++) {
            appendf(o, "[const core=%d cw=%04X]\r\n", cores[ci].id, (unsigned)cws[wi].cw);
            for (int k = 0; k < 5; k++)
                appendf(o, "%s %s\r\n", constNames[k], ext_str(consts[(ci * nCw + wi) * 5 + k]).c_str());
        }
        for (int op = 0; op < OP_COUNT; op++) {
            for (size_t wi = 0; wi < nCw; wi++) {
                const Acc& a = at(ci, op, wi);
                appendf(o, "[op name=%s core=%d cw=%04X set=%s]\r\n", kOps[op].name, cores[ci].id, (unsigned)cws[wi].cw,
                        kSets[kOps[op].set].name);
                appendf(o, "total ext=%016llX dbl=%016llX flt=%016llX\r\n", a.tot[0], a.tot[1], a.tot[2]);
                int nargs = kSets[kOps[op].set].nargs;
                if (cws[wi].cw != kGameCw) {
                    const Acc& gcw = at(ci, op, 0);
                    bool same = a.tot[0] == gcw.tot[0] && a.tot[1] == gcw.tot[1] && a.tot[2] == gcw.tot[2];
                    appendf(o, "note %s\r\n", same ? "identical-to-cw-027F" : "differs-from-cw-027F");
                    if (!same)
                        for (const Sample& s : a.samples) { o += "s "; o += sample_line(s.index, nargs, s.a, s.r); o += "\r\n"; }
                    continue;
                }
                if (ci > 0) {
                    const Acc& c0 = at(0, op, wi);
                    if (a.tot[0] == c0.tot[0] && a.tot[1] == c0.tot[1] && a.tot[2] == c0.tot[2] &&
                        memcmp(a.blocks.data(), c0.blocks.data(), sizeof(BlockSig) * a.blocks.size()) == 0) {
                        appendf(o, "same core=%d\r\n", cores[0].id);
                        continue;
                    }
                }
                for (const Sample& s : a.samples) { o += "s "; o += sample_line(s.index, nargs, s.a, s.r); o += "\r\n"; }
                for (size_t b = 0; b < a.blocks.size(); b++) {
                    const u32* s = a.blocks[b].s;
                    appendf(o, "b %u %08X%08X %08X%08X %08X%08X\r\n", (unsigned)b, s[0], s[1], s[2], s[3], s[4], s[5]);
                }
            }
        }
    }
    o += "\r\n[end]\r\n";

    if (!write_file(outPath, o)) {
        printf("\nBŁĄD: nie można zapisać pliku:\n  %s\n", utf8(outPath).c_str());
        printf("Skopiuj program do zwykłego folderu (np. na Pulpit) i uruchom go ponownie.\n");
        return 2;
    }
    printf("Gotowe w %.0f s.\n\nWynik zapisano w pliku:\n  %s\n\nOdeślij ten plik.\n", secs, utf8(outPath).c_str());
    return 0;
}

// ------------------------------------------------------------------------------------------------------------
//  dump: every argument and result of one block
// ------------------------------------------------------------------------------------------------------------

static int do_dump(const Opts& opts, const std::string& opName, u32 block)
{
    int op = op_by_name(opName);
    if (op < 0 || block >= kBlocks) { printf("dump: unknown instruction or block out of range (0..%u)\n", kBlocks - 1); return 2; }
    std::vector<CoreSel> cores = pick_cores(opts.cpus);
    CpuInfo cpu = cpu_info();
    static Arg args[kBlockSize];
    static Res res[kBlockSize];
    u32 set = (u32)kOps[op].set, cls = 0, cb = 0;
    locate_class(set, block, cls, cb);
    gen_block(set, block, args);
    std::string o;
    appendf(o, "x87table dump format=%d\r\n", FORMAT_VERSION);
    appendf(o, "program = x87table %s\r\n", X87TABLE_VERSION);
    appendf(o, "cpu.brand = %s\r\n", cpu.brand.c_str());
    appendf(o, "op = %s\r\ncw = %04X\r\nblock = %u\r\nclass = %s\r\n", kOps[op].name, opts.cw, block, kSets[set].classes[cls].name);
    for (const CoreSel& c : cores) {
        pin_to(c);
        x87_block(op, args, res, kBlockSize, (u16)opts.cw);
        appendf(o, "[dump core=%d]\r\n", c.id);
        for (u32 j = 0; j < kBlockSize; j++) { o += sample_line(block * kBlockSize + j, kSets[set].nargs, args[j], res[j]); o += "\r\n"; }
    }
    o += "[end]\r\n";
    wchar_t name[128];
    swprintf(name, 128, L"\\x87table_dump_%hs_%04X_b%u.txt", kOps[op].name, opts.cw, block);
    std::wstring outPath = opts.out.empty() ? exe_dir() + name : opts.out;
    if (!write_file(outPath, o)) { printf("dump: cannot write %s\n", utf8(outPath).c_str()); return 2; }
    printf("dump written: %s\n", utf8(outPath).c_str());
    return 0;
}

// ------------------------------------------------------------------------------------------------------------
//  compare
// ------------------------------------------------------------------------------------------------------------

struct SampleTxt { u32 index = 0; std::string a, b, e, d, f; };
struct OpSec {
    std::string op, set;
    int core = 0;
    u32 cw = 0;
    u64 tot[3] = { 0, 0, 0 };
    bool hasTot = false;
    int same = -1;
    std::vector<BlockSig> blocks;
    std::vector<SampleTxt> samples;
};
struct RFile {
    std::string label, path;
    bool isDump = false;
    std::map<std::string, std::string> hdr;
    std::map<std::string, std::string> setHash;
    std::map<std::string, std::string> consts;         // "core|cw|name" -> value
    std::vector<int> cores;
    std::vector<u32> cws;
    std::map<std::string, OpSec> ops;                  // "op|core|cw"
    std::vector<SampleTxt> dump;
};
static std::string op_key(const std::string& op, int core, u32 cw)
{
    char b[64];
    sprintf(b, "|%d|%04X", core, cw);
    return op + b;
}
static bool parse_sample(const std::string& line, SampleTxt& s)
{
    std::string body = line.substr(0, line.find(';'));
    std::vector<std::string> t = split_ws(body);
    if (t.empty()) return false;
    s.index = (u32)strtoul(t[0].c_str(), nullptr, 10);
    s.a = kv(t, "a"); s.b = kv(t, "b"); s.e = kv(t, "e"); s.d = kv(t, "d"); s.f = kv(t, "f");
    return !s.e.empty();
}
static bool load_result(const std::wstring& path, const char* label, RFile& f)
{
    std::vector<std::string> lines;
    f.label = label;
    f.path = utf8(path);
    if (!read_lines(path, lines) || lines.empty()) { printf("cannot read %s\n", f.path.c_str()); return false; }
    if (lines[0].compare(0, 13, "x87table dump") == 0) f.isDump = true;
    else if (lines[0].compare(0, 15, "x87table result") != 0) { printf("%s is not an x87table file\n", f.path.c_str()); return false; }
    f.hdr["format"] = kv(split_ws(lines[0]), "format");
    std::string kind;
    OpSec* cur = nullptr;
    std::string constPrefix;
    for (size_t i = 1; i < lines.size(); i++) {
        const std::string& l = lines[i];
        if (l.empty() || l[0] == '#') continue;
        if (l[0] == '[') {
            std::vector<std::string> t = split_ws(l.substr(1, l.find(']') == std::string::npos ? std::string::npos : l.find(']') - 1));
            kind = t.empty() ? "" : t[0];
            cur = nullptr;
            if (kind == "core") f.cores.push_back(atoi(kv(t, "id").c_str()));
            else if (kind == "const") constPrefix = kv(t, "core") + "|" + kv(t, "cw") + "|";
            else if (kind == "op") {
                OpSec s;
                s.op = kv(t, "name"); s.set = kv(t, "set");
                s.core = atoi(kv(t, "core").c_str());
                s.cw = (u32)strtoul(kv(t, "cw").c_str(), nullptr, 16);
                bool seen = false;
                for (u32 c : f.cws) seen = seen || c == s.cw;
                if (!seen) f.cws.push_back(s.cw);
                cur = &(f.ops[op_key(s.op, s.core, s.cw)] = s);
            }
            continue;
        }
        if (kind.empty()) {                              // header: key = value
            size_t eq = l.find(" = ");
            if (eq != std::string::npos) f.hdr[l.substr(0, eq)] = l.substr(eq + 3);
        } else if (kind == "args") {
            std::vector<std::string> t = split_ws(l);
            if (!t.empty() && t[0] == "set") f.setHash[kv(t, "name")] = kv(t, "hash");
        } else if (kind == "const") {
            std::vector<std::string> t = split_ws(l);
            if (t.size() == 2) f.consts[constPrefix + t[0]] = t[1];
        } else if (kind == "op" && cur) {
            if (l.compare(0, 6, "total ") == 0) {
                std::vector<std::string> t = split_ws(l);
                cur->tot[0] = strtoull(kv(t, "ext").c_str(), nullptr, 16);
                cur->tot[1] = strtoull(kv(t, "dbl").c_str(), nullptr, 16);
                cur->tot[2] = strtoull(kv(t, "flt").c_str(), nullptr, 16);
                cur->hasTot = true;
            } else if (l.compare(0, 5, "same ") == 0) {
                cur->same = atoi(kv(split_ws(l), "core").c_str());
            } else if (l.compare(0, 2, "s ") == 0) {
                SampleTxt s;
                if (parse_sample(l.substr(2), s)) cur->samples.push_back(s);
            } else if (l.compare(0, 2, "b ") == 0) {
                std::vector<std::string> t = split_ws(l);
                BlockSig b;
                memset(&b, 0, sizeof(b));
                if (t.size() == 5)
                    for (int r = 0; r < 3; r++) {
                        u64 v = strtoull(t[2 + r].c_str(), nullptr, 16);
                        b.s[2 * r] = (u32)(v >> 32); b.s[2 * r + 1] = (u32)v;
                    }
                cur->blocks.push_back(b);
            }
        } else if (kind == "dump") {
            SampleTxt s;
            if (parse_sample(l, s)) f.dump.push_back(s);
        }
    }
    return true;
}
static const OpSec* find_op(const RFile& f, const std::string& op, int core, u32 cw)
{
    auto it = f.ops.find(op_key(op, core, cw));
    if (it == f.ops.end()) return nullptr;
    if (it->second.same >= 0) {                          // detail shared with another core of the same file
        auto jt = f.ops.find(op_key(op, it->second.same, cw));
        if (jt != f.ops.end()) return &jt->second;
    }
    return &it->second;
}

static void print_arg(int op, u32 index, u32 cw, bool withLocal)
{
    static Arg args[kBlockSize];
    static Res res[kBlockSize];
    u32 set = (u32)kOps[op].set;
    gen_block(set, index / kBlockSize, args);
    const Arg& a = args[index % kBlockSize];
    printf("        argument #%u: a=%s (~%.17g)", index, ext_str(a.a).c_str(), ext_to_double(&a.a));
    if (kSets[set].nargs == 2) printf("  b=%s (~%.17g)", ext_str(a.b).c_str(), ext_to_double(&a.b));
    printf("\n");
    if (withLocal) {
        x87_block(op, &a, res, 1, (u16)cw);
        printf("        the PC running this comparison: ext=%s dbl=%016llX flt=%08X (~%.17g)\n",
               ext_str(res[0].e).c_str(), res[0].d, res[0].f, f64_bits(res[0].d));
    }
}

static int compare_dumps(const RFile& A, const RFile& B)
{
    printf("dump A: %s  [%s] %s cw=%s block=%s\n", A.path.c_str(), A.hdr.count("cpu.brand") ? A.hdr.at("cpu.brand").c_str() : "?",
           A.hdr.count("op") ? A.hdr.at("op").c_str() : "?", A.hdr.count("cw") ? A.hdr.at("cw").c_str() : "?",
           A.hdr.count("block") ? A.hdr.at("block").c_str() : "?");
    printf("dump B: %s  [%s]\n", B.path.c_str(), B.hdr.count("cpu.brand") ? B.hdr.at("cpu.brand").c_str() : "?");
    std::map<u32, const SampleTxt*> mb;
    for (const auto& s : B.dump) if (!mb.count(s.index)) mb[s.index] = &s;
    u32 n = 0, ne = 0, nd = 0, nf = 0, nargdiff = 0;
    const SampleTxt* fa[3] = { nullptr, nullptr, nullptr };
    const SampleTxt* fb[3] = { nullptr, nullptr, nullptr };
    std::map<u32, bool> seen;
    for (const auto& s : A.dump) {
        if (seen[s.index]) continue;
        seen[s.index] = true;
        auto it = mb.find(s.index);
        if (it == mb.end()) continue;
        const SampleTxt& t = *it->second;
        n++;
        if (s.a != t.a || s.b != t.b) nargdiff++;
        if (s.e != t.e) { if (!ne++) { fa[0] = &s; fb[0] = &t; } }
        if (s.d != t.d) { if (!nd++) { fa[1] = &s; fb[1] = &t; } }
        if (s.f != t.f) { if (!nf++) { fa[2] = &s; fb[2] = &t; } }
    }
    if (nargdiff) printf("ERROR: %u arguments differ - the two dumps are not of the same block or program\n", nargdiff);
    printf("%u arguments compared: ext80 differs in %u, double in %u, float in %u\n", n, ne, nd, nf);
    static const char* rn[3] = { "ext80", "double", "float" };
    for (int r = 0; r < 3; r++)
        if (fa[r]) {
            printf("first difference (%s): #%u a=%s b=%s\n", rn[r], fa[r]->index, fa[r]->a.c_str(), fa[r]->b.c_str());
            printf("    A: ext=%s dbl=%s flt=%s\n", fa[r]->e.c_str(), fa[r]->d.c_str(), fa[r]->f.c_str());
            printf("    B: ext=%s dbl=%s flt=%s\n", fb[r]->e.c_str(), fb[r]->d.c_str(), fb[r]->f.c_str());
        }
    return (nargdiff || n == 0) ? 2 : ((ne || nd || nf) ? 1 : 0);
}

static int do_compare(const std::wstring& pa, const std::wstring& pb)
{
    RFile A, B;
    if (!load_result(pa, "A", A) || !load_result(pb, "B", B)) return 2;
    if (A.isDump != B.isDump) { printf("one file is a result and the other a dump\n"); return 2; }
    if (A.isDump) return compare_dumps(A, B);

    auto H = [](const RFile& f, const char* k) { auto it = f.hdr.find(k); return it == f.hdr.end() ? std::string("?") : it->second; };
    for (const RFile* f : { &A, &B }) {
        printf("%s: %s\n", f->label.c_str(), f->path.c_str());
        printf("   %s | %s | %s | cores measured: %u | %s\n", H(*f, "cpu.brand").c_str(), H(*f, "cpu.vendor").c_str(),
               H(*f, "cpu.signature").c_str(), (unsigned)f->cores.size(), H(*f, "program").c_str());
    }
    bool bad = false;
    if (H(A, "format") != H(B, "format") || H(A, "args.count") != H(B, "args.count") || H(A, "args.block") != H(B, "args.block")) {
        printf("ERROR: the files have different formats\n"); bad = true;
    }
    if (H(A, "program") != H(B, "program")) printf("WARNING: different program versions (%s, %s)\n", H(A, "program").c_str(), H(B, "program").c_str());
    char own[64];
    sprintf(own, "x87table %s", X87TABLE_VERSION);
    bool ownVersion = H(A, "program") == own && H(B, "program") == own && atoi(H(A, "args.block").c_str()) == (int)kBlockSize;
    for (const auto& s : A.setHash) {
        auto it = B.setHash.find(s.first);
        if (it == B.setHash.end() || it->second != s.second) { printf("ERROR: argument set '%s' differs - the results cannot be compared\n", s.first.c_str()); bad = true; }
    }
    if (A.setHash.empty() || A.setHash.size() != B.setHash.size()) { printf("ERROR: argument sets missing\n"); bad = true; }
    if (bad) return 2;
    printf("arguments: identical in both files (%s per instruction)\n", H(A, "args.count").c_str());

    u32 constDiff = 0;
    for (const auto& c : A.consts) {
        auto it = B.consts.find(c.first);
        if (it != B.consts.end() && it->second != c.second) { printf("constant %s: A=%s B=%s\n", c.first.c_str(), c.second.c_str(), it->second.c_str()); constDiff++; }
    }
    printf("constants (fldpi, fldl2e, fldl2t, fldlg2, fldln2): %s\n\n", constDiff ? "DIFFERENT" : "equal");

    static const char* rn[3] = { "ext80", "double", "float" };
    std::vector<u32> cws;
    cws.push_back(kGameCw);
    for (u32 c : A.cws) if (c != kGameCw) cws.push_back(c);
    bool multi = A.cores.size() > 1 || B.cores.size() > 1;
    std::vector<std::string> sumEq, sumDiff;
    bool sqrtEqual = true, anyMissing = false;

    for (u32 cw : cws) {
        bool game = cw == kGameCw;
        printf("control word %04X%s\n", cw, game ? " - the one the game runs with" : " - for information (totals only)");
        for (int op = 0; op < OP_COUNT; op++) {
            bool opEqual = true;
            for (int ca : A.cores) for (int cb : B.cores) {
                const OpSec* sa = find_op(A, kOps[op].name, ca, cw);
                const OpSec* sb = find_op(B, kOps[op].name, cb, cw);
                auto ra = A.ops.find(op_key(kOps[op].name, ca, cw));
                auto rb = B.ops.find(op_key(kOps[op].name, cb, cw));
                if (!sa || !sb || !ra->second.hasTot || !rb->second.hasTot) {
                    if (game || (sa != nullptr) != (sb != nullptr)) { printf("  %-6s  missing in %s\n", kOps[op].name, !sa ? "A" : "B"); anyMissing = anyMissing || game; }
                    continue;
                }
                bool eq[3];
                for (int r = 0; r < 3; r++) eq[r] = ra->second.tot[r] == rb->second.tot[r];
                printf("  %-6s", kOps[op].name);
                if (multi) printf(" A.core%d-B.core%d", ca, cb);
                for (int r = 0; r < 3; r++) printf("  %s: %s", rn[r], eq[r] ? "equal    " : "DIFFERENT");
                printf("\n");
                if (eq[0] && eq[1] && eq[2]) continue;
                opEqual = false;
                if (!game) continue;
                if (sa->blocks.size() != kBlocks || sb->blocks.size() != kBlocks) { printf("      (no block data)\n"); continue; }
                u32 set = (u32)kOps[op].set;
                for (int r = 0; r < 3; r++) {
                    if (eq[r]) continue;
                    u32 nd = 0;
                    int first = -1;
                    std::vector<u32> perClass(kSets[set].classes.size(), 0);
                    for (u32 b = 0; b < kBlocks; b++) {
                        if (sa->blocks[b].s[2 * r] == sb->blocks[b].s[2 * r] && sa->blocks[b].s[2 * r + 1] == sb->blocks[b].s[2 * r + 1]) continue;
                        if (first < 0) first = (int)b;
                        nd++;
                        u32 cls = 0, cbk = 0;
                        locate_class(set, b, cls, cbk);
                        perClass[cls]++;
                    }
                    printf("      %s: %u of %u blocks differ:", rn[r], nd, kBlocks);
                    for (size_t c = 0; c < perClass.size(); c++)
                        if (perClass[c]) printf(" %s %u/%u", kSets[set].classes[c].name, perClass[c], kSets[set].classes[c].blocks);
                    printf("\n");
                    if (first < 0) { printf("        (the totals differ but no block does - damaged file?)\n"); continue; }
                    u32 cls = 0, cbk = 0;
                    locate_class(set, (u32)first, cls, cbk);
                    printf("        first differing block %d = arguments %u..%u, class %s\n", first, (u32)first * kBlockSize,
                           (u32)first * kBlockSize + kBlockSize - 1, kSets[set].classes[cls].name);
                    int p = locate_single(sa->blocks[first].s[2 * r], sa->blocks[first].s[2 * r + 1],
                                          sb->blocks[first].s[2 * r], sb->blocks[first].s[2 * r + 1]);
                    if (p >= 0) {
                        printf("        exactly one argument differs in it - the first differing argument:\n");
                        if (ownVersion) print_arg(op, (u32)first * kBlockSize + (u32)p, cw, true);
                        else printf("        argument #%u\n", (u32)first * kBlockSize + (u32)p);
                    } else {
                        printf("        several arguments differ in it; to list them run on both PCs:  x87table dump %s %d\n", kOps[op].name, first);
                        printf("        and compare the two dump files.\n");
                    }
                }
                // samples: the first arguments of every class, with full values in both files
                size_t ns = sa->samples.size() < sb->samples.size() ? sa->samples.size() : sb->samples.size();
                u32 shown = 0, nsd = 0;
                for (size_t i = 0; i < ns; i++) {
                    const SampleTxt& x = sa->samples[i];
                    const SampleTxt& y = sb->samples[i];
                    if (x.index != y.index || (x.e == y.e && x.d == y.d && x.f == y.f)) continue;
                    nsd++;
                    if (shown >= 2) continue;
                    shown++;
                    u32 cls = 0, cbk = 0;
                    locate_class(set, x.index / kBlockSize, cls, cbk);
                    printf("      %s sample: #%u (class %s) a=%s b=%s\n", shown == 1 ? "first differing" : "next differing", x.index,
                           kSets[set].classes[cls].name, x.a.c_str(), x.b.c_str());
                    printf("        A: ext=%s dbl=%s flt=%s\n", x.e.c_str(), x.d.c_str(), x.f.c_str());
                    printf("        B: ext=%s dbl=%s flt=%s\n", y.e.c_str(), y.d.c_str(), y.f.c_str());
                }
                printf("      samples (first %u arguments of every class): %u of %u differ\n", kSamples, nsd, (unsigned)ns);
            }
            if (game) {
                (opEqual ? sumEq : sumDiff).push_back(kOps[op].name);
                if (op == OP_FSQRT && !opEqual) sqrtEqual = false;
            }
        }
        printf("\n");
    }

    for (const RFile* f : { &A, &B })
        if (f->cores.size() > 1)
            for (int op = 0; op < OP_COUNT; op++)
                for (size_t i = 1; i < f->cores.size(); i++) {
                    auto it = f->ops.find(op_key(kOps[op].name, f->cores[i], kGameCw));
                    if (it != f->ops.end() && it->second.same < 0)
                        printf("NOTE: file %s: %s differs between the kinds of core of the same processor (core %d vs core %d)\n",
                               f->label.c_str(), kOps[op].name, f->cores[i], f->cores[0]);
                }

    printf("SUMMARY for control word %04X (the game):\n", (unsigned)kGameCw);
    printf("  equal    :");
    for (const auto& s : sumEq) printf(" %s", s.c_str());
    printf("%s\n  different:", sumEq.empty() ? " -" : "");
    for (const auto& s : sumDiff) printf(" %s", s.c_str());
    printf("%s\n", sumDiff.empty() ? " -" : "");
    printf("  IEEE control (fsqrt): %s\n", sqrtEqual ? "equal, as required" : "DIFFERENT - the measurement itself is suspect");
    if (anyMissing) { printf("VERDICT: INCOMPLETE (sections missing)\n"); return 2; }
    printf("VERDICT: %s\n", sumDiff.empty() ? "EQUAL" : "DIFFERENT");
    return sumDiff.empty() ? 0 : 1;
}

// ------------------------------------------------------------------------------------------------------------

static void usage()
{
    printf("x87table %s - table of x87 transcendental results (co-op gate G1a)\n\n", X87TABLE_VERSION);
    printf("  x87table                       compute; writes x87table_result.txt next to the program\n");
    printf("  x87table compare a.txt b.txt   compare two result files (or two dump files)\n");
    printf("  x87table dump <op> <block>     write every argument and result of one block (0..%u)\n", kBlocks - 1);
    printf("\noptions: --out=<file>  --nopause  --cw=<hex> (dump)  --cpus=<n,n,..> (logical processors to measure)\n");
    printf("         --flip=<op>:<index>[:<count>[:<edf>]]  test aid: flips the lowest bit of results\n");
    printf("instructions:");
    for (int i = 0; i < OP_COUNT; i++) printf(" %s", kOps[i].name);
    printf("\n");
}

int wmain(int argc, wchar_t** argv)
{
    _mm_setcsr(0x1F80);                                  // SSE: round to nearest, no flush-to-zero, whatever was inherited
    UINT oldCp = GetConsoleOutputCP();
    SetConsoleOutputCP(CP_UTF8);

    for (u32 s = 0; s < SET_COUNT; s++) {
        u32 n = 0;
        for (const auto& c : kSets[s].classes) n += c.blocks;
        if (n != kBlocks) { printf("internal error: set %s has %u blocks\n", kSets[s].name, n); return 3; }
    }
    init_specials();

    Opts opts;
    std::vector<std::wstring> pos_;
    for (int i = 1; i < argc; i++) {
        std::wstring a = argv[i];
        if (a == L"--nopause") opts.nopause = true;
        else if (a.compare(0, 6, L"--out=") == 0) opts.out = a.substr(6);
        else if (a.compare(0, 5, L"--cw=") == 0) opts.cw = (u32)wcstoul(a.c_str() + 5, nullptr, 16) & 0xFFFF;
        else if (a.compare(0, 7, L"--cpus=") == 0) {
            std::string s = narrow(a.substr(7));
            for (size_t p = 0; p < s.size();) {
                size_t e = s.find(',', p);
                if (e == std::string::npos) e = s.size();
                int n = atoi(s.substr(p, e - p).c_str());
                if (n >= 0 && n < 32) opts.cpus.push_back(n);
                p = e + 1;
            }
        } else if (a.compare(0, 7, L"--flip=") == 0) {
            std::string s = narrow(a.substr(7));
            std::vector<std::string> parts;
            for (size_t p = 0; p <= s.size();) {
                size_t e = s.find(':', p);
                if (e == std::string::npos) e = s.size();
                parts.push_back(s.substr(p, e - p));
                p = e + 1;
            }
            if (parts.size() >= 2) {
                opts.flipOp = op_by_name(parts[0]);
                opts.flipIndex = (u32)strtoul(parts[1].c_str(), nullptr, 10);
                if (parts.size() >= 3) opts.flipCount = (u32)strtoul(parts[2].c_str(), nullptr, 10);
                if (parts.size() >= 4) opts.flipWhat = parts[3];
            }
        } else if (a == L"-h" || a == L"--help" || a == L"/?" || a == L"help") { usage(); SetConsoleOutputCP(oldCp); return 0; }
        else pos_.push_back(a);
    }

    int rc;
    if (!pos_.empty() && pos_[0] == L"compare") {
        if (pos_.size() != 3) { usage(); rc = 2; }
        else rc = do_compare(pos_[1], pos_[2]);
    } else if (!pos_.empty() && pos_[0] == L"dump") {
        if (pos_.size() != 3) { usage(); rc = 2; }
        else rc = do_dump(opts, narrow(pos_[1]), (u32)wcstoul(pos_[2].c_str(), nullptr, 10));
    } else if (pos_.empty() || pos_[0] == L"run") {
        rc = do_run(opts);
        // Started by a double click the console belongs to this program alone and would close at once.
        DWORD pids[2];
        if (!opts.nopause && GetConsoleProcessList(pids, 2) == 1 && GetFileType(GetStdHandle(STD_INPUT_HANDLE)) == FILE_TYPE_CHAR) {
            printf("\nNaciśnij Enter, aby zamknąć okno.\n");
            fflush(stdout);
            getchar();
        }
    } else { usage(); rc = 2; }

    fflush(stdout);
    SetConsoleOutputCP(oldCp);
    return rc;
}
