#include "coop_fpu.h"

#if SHERWOODFIX_COOP
#include "../logger.h"
#include "../pattern.h"
#include <windows.h>
#include <emmintrin.h>
#include <bit>
#include <cstdint>
#include <cstdio>
#include <cstring>

// See coop_fpu.h. Nothing here is made before DllMain: constexpr values and plain variables only (docs\COOP_PLAN.md §9
// item 10). The functions below use only IEEE-defined operations on doubles (+ - * / and the square root, SSE2), so a
// given argument gives the same bits on every processor; the accuracy is that of the series (an ulp or two of double -
// the game rounds most results to float).

namespace Coop::Fpu {
namespace {

constexpr double __vectorcall D(uint64_t b) { return std::bit_cast<double>(b); }
inline uint64_t __vectorcall Bits(double d) { return std::bit_cast<uint64_t>(d); }
inline double __vectorcall Abs(double x) { return std::bit_cast<double>(Bits(x) & 0x7FFFFFFFFFFFFFFFULL); }
inline bool __vectorcall SignBit(double x) { return (Bits(x) >> 63) != 0; }
inline bool __vectorcall IsNan(double x) { return x != x; }
inline bool __vectorcall IsInf(double x) { return (Bits(x) & 0x7FFFFFFFFFFFFFFFULL) == 0x7FF0000000000000ULL; }
inline double __vectorcall Sqrt(double x) { return _mm_cvtsd_f64(_mm_sqrt_sd(_mm_setzero_pd(), _mm_set_sd(x))); }

constexpr double kInf = D(0x7FF0000000000000ULL);
constexpr double kNaN = D(0xFFF8000000000000ULL);          // the x87's (and SSE2's) default NaN: "real indefinite"
constexpr double kTwo51 = 2251799813685248.0;               // 2^51
constexpr double kRound = 6755399441055744.0;               // 1.5 * 2^52: adding it rounds to an integer (ties to even)

// pi/2 in three parts (33, 33 and 53 bits): k * P1 and k * P2 are exact for |k| < 2^20 (Cody & Waite)
constexpr double kPio2_1 = D(0x3FF921FB54400000ULL);
constexpr double kPio2_2 = D(0x3DD0B4611A600000ULL);
constexpr double kPio2_3 = D(0x3BA3198A2E037073ULL);
constexpr double kInvPio2 = D(0x3FE45F306DC9C883ULL);
constexpr double kPi = D(0x400921FB54442D18ULL);
constexpr double kPi_2 = D(0x3FF921FB54442D18ULL);
constexpr double kPi_4 = D(0x3FE921FB54442D18ULL);
constexpr double k3Pi_4 = D(0x4002D97C7F3321D2ULL);
constexpr double kPi_6 = D(0x3FE0C152382D7366ULL);
constexpr double kSqrt3 = D(0x3FFBB67AE8584CAAULL);
constexpr double kTanPi12 = D(0x3FD126145E9ECD56ULL);       // 2 - sqrt(3)
constexpr double kSqrt2 = D(0x3FF6A09E667F3BCDULL);
constexpr double kLn2 = D(0x3FE62E42FEFA39EFULL);
constexpr double kInvLn2 = D(0x3FF71547652B82FEULL);

// Taylor coefficients, each the double nearest to the exact fraction
constexpr double kS[9] = {   // (-1)^k / (2k+1)!, k = 1..9: sin r = r + r z (S1 + z (S2 + ...)), z = r^2
    D(0xBFC5555555555555ULL), D(0x3F81111111111111ULL), D(0xBF2A01A01A01A01AULL), D(0x3EC71DE3A556C734ULL),
    D(0xBE5AE64567F544E4ULL), D(0x3DE6124613A86D09ULL), D(0xBD6AE7F3E733B81FULL), D(0x3CE952C77030AD4AULL),
    D(0xBC62F49B46814157ULL)};
constexpr double kC[10] = {  // (-1)^k / (2k)!, k = 1..10: cos r = 1 + z (C1 + z (C2 + ...))
    D(0xBFE0000000000000ULL), D(0x3FA5555555555555ULL), D(0xBF56C16C16C16C17ULL), D(0x3EFA01A01A01A01AULL),
    D(0xBE927E4FB7789F5CULL), D(0x3E21EED8EFF8D898ULL), D(0xBDA93974A8C07C9DULL), D(0x3D2AE7F3E733B81FULL),
    D(0xBCA6827863B97D97ULL), D(0x3C1E542BA4020225ULL)};
constexpr double kA[16] = {  // (-1)^k / (2k+1), k = 1..16: atan u = u + u z (A1 + z (A2 + ...)), |u| <= 2 - sqrt(3)
    D(0xBFD5555555555555ULL), D(0x3FC999999999999AULL), D(0xBFC2492492492492ULL), D(0x3FBC71C71C71C71CULL),
    D(0xBFB745D1745D1746ULL), D(0x3FB3B13B13B13B14ULL), D(0xBFB1111111111111ULL), D(0x3FAE1E1E1E1E1E1EULL),
    D(0xBFAAF286BCA1AF28ULL), D(0x3FA8618618618618ULL), D(0xBFA642C8590B2164ULL), D(0x3FA47AE147AE147BULL),
    D(0xBFA2F684BDA12F68ULL), D(0x3FA1A7B9611A7B96ULL), D(0xBFA0842108421084ULL), D(0x3F9F07C1F07C1F08ULL)};
constexpr double kL[12] = {  // 1 / (2k+1), k = 1..12: ln m = 2s (1 + z (L1 + z (L2 + ...))), s = (m-1)/(m+1)
    D(0x3FD5555555555555ULL), D(0x3FC999999999999AULL), D(0x3FC2492492492492ULL), D(0x3FBC71C71C71C71CULL),
    D(0x3FB745D1745D1746ULL), D(0x3FB3B13B13B13B14ULL), D(0x3FB1111111111111ULL), D(0x3FAE1E1E1E1E1E1EULL),
    D(0x3FAAF286BCA1AF28ULL), D(0x3FA8618618618618ULL), D(0x3FA642C8590B2164ULL), D(0x3FA47AE147AE147BULL)};
constexpr double kE[16] = {  // 1 / n!, n = 2..17: e^w = 1 + w + w^2 (E2 + w (E3 + ...))
    D(0x3FE0000000000000ULL), D(0x3FC5555555555555ULL), D(0x3FA5555555555555ULL), D(0x3F81111111111111ULL),
    D(0x3F56C16C16C16C17ULL), D(0x3F2A01A01A01A01AULL), D(0x3EFA01A01A01A01AULL), D(0x3EC71DE3A556C734ULL),
    D(0x3E927E4FB7789F5CULL), D(0x3E5AE64567F544E4ULL), D(0x3E21EED8EFF8D898ULL), D(0x3DE6124613A86D09ULL),
    D(0x3DA93974A8C07C9DULL), D(0x3D6AE7F3E733B81FULL), D(0x3D2AE7F3E733B81FULL), D(0x3CE952C77030AD4AULL)};

template <size_t N>
inline double __vectorcall Horner(const double (&c)[N], double z) {
    double p = c[N - 1];
    for (size_t i = N - 1; i-- > 0;) p = c[i] + z * p;
    return p;
}

// the nearest integer (ties to even) for |v| < 2^51; larger values are integers (or halves) already
inline double __vectorcall RoundInt(double v) {
    if (!(Abs(v) < kTwo51)) return v;
    return v >= 0.0 ? (v + kRound) - kRound : (v - kRound) + kRound;
}
inline double __vectorcall Floor(double v) {
    if (!(Abs(v) < kTwo51)) return v;
    const double t = RoundInt(v);
    return t > v ? t - 1.0 : t;
}

inline double __vectorcall KSin(double r) { const double z = r * r; return r + r * z * Horner(kS, z); }
inline double __vectorcall KCos(double r) { const double z = r * r; return 1.0 + z * Horner(kC, z); }

// x = k pi/2 + r, |r| <= ~pi/4; the quadrant k mod 4
int __vectorcall Reduce(double x, double& r) {
    const double k = RoundInt(x * kInvPio2);
    r = ((x - k * kPio2_1) - k * kPio2_2) - k * kPio2_3;
    const double q = k - 4.0 * Floor(k * 0.25);
    return static_cast<int>(q) & 3;
}

// atan of 0 <= t <= 1
double __vectorcall AtanUnit(double t) {
    double u = t, base = 0.0;
    if (t > kTanPi12) { u = (t * kSqrt3 - 1.0) / (t + kSqrt3); base = kPi_6; }   // atan t = pi/6 + atan u
    const double z = u * u;
    return base + (u + u * z * Horner(kA, z));
}

// v * 2^k
double __vectorcall Scale(double v, int k) {
    if (k > 1023) { v *= D(0x7FE0000000000000ULL); k -= 1023; if (k > 1023) k = 1023; }
    else if (k < -1022) { v *= D(0x0010000000000000ULL); k += 1022; if (k < -1022) k = -1022; }
    return v * D(static_cast<uint64_t>(k + 1023) << 52);
}

double __vectorcall Exp2(double t) {
    if (IsNan(t)) return t;
    if (t >= 1024.0) return kInf;
    if (t <= -1100.0) return 0.0;
    const double k = RoundInt(t);
    const double w = (t - k) * kLn2;                     // |w| <= ln2 / 2
    const double ew = 1.0 + w + w * w * Horner(kE, w);
    return Scale(ew, static_cast<int>(k));
}

bool __vectorcall IsOddInt(double a) { return a < 9007199254740992.0 && Floor(a * 0.5) * 2.0 != a; }   // a = |y|, an integer

// the helpers' calls (the game's thread; "co fpu")
struct Counts { uint32_t sin, cos, tan, atan2, acos, pow; };
Counts g_n{};
bool g_installed = false;
int g_sites = 0;
char g_siteList[200] = {};
double g_cos05 = 0.0, g_tan03 = 0.0;    // the constants of 0x004864DB and 0x0047B958, computed here

// MXCSR with the defaults (round to nearest, no flush to zero) while the functions run
struct Csr {
    unsigned old;
    Csr() : old(_mm_getcsr()) { if ((old & ~0x3Fu) != 0x1F80u) _mm_setcsr(0x1F80u); }
    ~Csr() { if ((old & ~0x3Fu) != 0x1F80u) _mm_setcsr(old); }
};

} // namespace

double __vectorcall Sin(double x) {
    if (IsNan(x)) return x;
    if (IsInf(x)) return kNaN;
    if (Abs(x) >= 9223372036854775808.0) return x;        // fsin leaves |x| >= 2^63 alone
    double r;
    switch (Reduce(x, r)) {
        case 0: return KSin(r);
        case 1: return KCos(r);
        case 2: return -KSin(r);
        default: return -KCos(r);
    }
}

double __vectorcall Cos(double x) {
    if (IsNan(x)) return x;
    if (IsInf(x)) return kNaN;
    if (Abs(x) >= 9223372036854775808.0) return x;
    double r;
    switch (Reduce(x, r)) {
        case 0: return KCos(r);
        case 1: return -KSin(r);
        case 2: return -KCos(r);
        default: return KSin(r);
    }
}

double __vectorcall Tan(double x) {
    if (IsNan(x)) return x;
    if (IsInf(x)) return kNaN;
    if (Abs(x) >= 9223372036854775808.0) return x;
    double r;
    const int q = Reduce(x, r);
    const double s = KSin(r), c = KCos(r);
    return (q & 1) ? -c / s : s / c;
}

double __vectorcall Atan2(double y, double x) {
    if (IsNan(x) || IsNan(y)) return x + y;
    const bool ny = SignBit(y), nx = SignBit(x);
    const double ay = Abs(y), ax = Abs(x);
    double r;
    if (ay == 0.0) r = nx ? kPi : 0.0;
    else if (ax == 0.0) r = kPi_2;
    else if (IsInf(ay) && IsInf(ax)) r = nx ? k3Pi_4 : kPi_4;
    else if (IsInf(ax)) r = nx ? kPi : 0.0;
    else if (IsInf(ay)) r = kPi_2;
    else {
        r = ay <= ax ? AtanUnit(ay / ax) : kPi_2 - AtanUnit(ax / ay);
        if (nx) r = kPi - r;
    }
    return ny ? -r : r;
}

double __vectorcall Acos(double x) { return Atan2(Sqrt((1.0 + x) * (1.0 - x)), x); }

double __vectorcall Log2(double x) {
    if (IsNan(x)) return x;
    if (x < 0.0) return kNaN;
    if (x == 0.0) return -kInf;
    if (IsInf(x)) return x;
    uint64_t b = Bits(x);
    int e = static_cast<int>((b >> 52) & 0x7FF);
    if (e == 0) { b = Bits(x * D(0x4350000000000000ULL)); e = static_cast<int>((b >> 52) & 0x7FF) - 54; }   // subnormal: x 2^54
    e -= 1023;
    double m = D((b & 0x000FFFFFFFFFFFFFULL) | 0x3FF0000000000000ULL);   // [1, 2)
    if (m > kSqrt2) { m *= 0.5; ++e; }
    const double s = (m - 1.0) / (m + 1.0);
    const double z = s * s;
    const double ln = 2.0 * s + 2.0 * s * z * Horner(kL, z);
    return static_cast<double>(e) + ln * kInvLn2;
}

double __vectorcall Pow(double x, double y) {
    if (y == 0.0) return 1.0;
    if (IsNan(x) || IsNan(y)) return x + y;
    if (x == 1.0) return 1.0;
    const double ay = Abs(y);
    const bool yInt = !(ay < 4503599627370496.0) || Floor(ay) == ay;
    if (yInt && ay <= 1024.0) {                           // whole powers by squaring: x * x for y = 2
        int n = static_cast<int>(ay);
        double b = x, r = 1.0;
        while (n) { if (n & 1) r *= b; n >>= 1; if (n) b *= b; }
        return SignBit(y) ? 1.0 / r : r;
    }
    if (IsInf(y)) {
        const double ax = Abs(x);
        if (ax == 1.0) return 1.0;
        return ((ax > 1.0) != SignBit(y)) ? kInf : 0.0;
    }
    if (x == 0.0 || IsInf(x)) {
        const bool odd = yInt && IsOddInt(ay);
        const bool big = (x == 0.0) == SignBit(y);       // 0^-y and inf^+y are infinite
        const double mag = big ? kInf : 0.0;
        return (odd && SignBit(x)) ? -mag : mag;
    }
    if (x < 0.0) {
        if (!yInt) return kNaN;
        const double r = Exp2(y * Log2(-x));
        return IsOddInt(ay) ? -r : r;
    }
    return Exp2(y * Log2(x));
}

} // namespace Coop::Fpu

// ---- the x87 side ------------------------------------------------------------------------------------------------------
// cdecl functions (result in st(0)) for the naked helpers below
extern "C" double __cdecl SherwoodFixFpuSin(double x) { Coop::Fpu::Csr c; ++Coop::Fpu::g_n.sin; return Coop::Fpu::Sin(x); }
extern "C" double __cdecl SherwoodFixFpuCos(double x) { Coop::Fpu::Csr c; ++Coop::Fpu::g_n.cos; return Coop::Fpu::Cos(x); }
extern "C" double __cdecl SherwoodFixFpuTan(double x) { Coop::Fpu::Csr c; ++Coop::Fpu::g_n.tan; return Coop::Fpu::Tan(x); }
extern "C" double __cdecl SherwoodFixFpuAtan2(double y, double x) { Coop::Fpu::Csr c; ++Coop::Fpu::g_n.atan2; return Coop::Fpu::Atan2(y, x); }
extern "C" double __cdecl SherwoodFixFpuAcos(double x) { Coop::Fpu::Csr c; ++Coop::Fpu::g_n.acos; return Coop::Fpu::Acos(x); }
extern "C" double __cdecl SherwoodFixFpuPow(double x, double y) { Coop::Fpu::Csr c; ++Coop::Fpu::g_n.pow; return Coop::Fpu::Pow(x, y); }

// st(0) = f(st(0)) - like the instruction, every general register and the flags kept. The x87 stack is one deeper at
// most while the C function runs (its result), as with the instruction itself.
extern "C" __declspec(naked) void SherwoodFixX87Sin() {
    __asm {
        pushfd
        pushad
        sub esp, 8
        fstp qword ptr [esp]
        call SherwoodFixFpuSin
        add esp, 8
        popad
        popfd
        ret
    }
}
extern "C" __declspec(naked) void SherwoodFixX87Cos() {
    __asm {
        pushfd
        pushad
        sub esp, 8
        fstp qword ptr [esp]
        call SherwoodFixFpuCos
        add esp, 8
        popad
        popfd
        ret
    }
}
// "fptan; fstp st(0)" (both sites drop fptan's 1.0 at once)
extern "C" __declspec(naked) void SherwoodFixX87Tan() {
    __asm {
        pushfd
        pushad
        sub esp, 8
        fstp qword ptr [esp]
        call SherwoodFixFpuTan
        add esp, 8
        popad
        popfd
        ret
    }
}
// fpatan: st(1) = atan2(st(1), st(0)), pop
extern "C" __declspec(naked) void SherwoodFixX87Patan() {
    __asm {
        pushfd
        pushad
        sub esp, 16
        fstp qword ptr [esp + 8]
        fstp qword ptr [esp]
        call SherwoodFixFpuAtan2
        add esp, 16
        popad
        popfd
        ret
    }
}
// the CRT's _CIacos (0x006432E0, jumped to from its entry): st(0) = acos(st(0)), back to its caller
extern "C" __declspec(naked) void SherwoodFixX87Acos() {
    __asm {
        pushfd
        pushad
        sub esp, 8
        fstp qword ptr [esp]
        call SherwoodFixFpuAcos
        add esp, 8
        popad
        popfd
        ret
    }
}
// the CRT's _CIpow (0x00643030): st(1) ^ st(0), both popped, the result pushed
extern "C" __declspec(naked) void SherwoodFixX87Pow() {
    __asm {
        pushfd
        pushad
        sub esp, 16
        fstp qword ptr [esp + 8]
        fstp qword ptr [esp]
        call SherwoodFixFpuPow
        add esp, 16
        popad
        popfd
        ret
    }
}

// The sites (jumped to; esp as at the site): the displaced instructions with the helpers in place of the x87 ones, and a
// count of the site's runs ("co fpu"; the flags kept).
static uint32_t s_fpuSite[6];   // rotate, rotate2, angle, phases1, phases2, aim
// 0x005FC9AC..0x005FC9B8 (the rotation 0x005FC9A0): fld [esp+4]; fsin; fld [esp+4]; fcos
extern "C" __declspec(naked) void SherwoodFixFpuRotate() {
    __asm {
        fld dword ptr [esp + 4]
        call SherwoodFixX87Sin
        fld dword ptr [esp + 4]
        call SherwoodFixX87Cos
        pushfd
        inc dword ptr [s_fpuSite + 0]
        popfd
        push 0x005FC9B8
        ret
    }
}
// 0x005FCA20..0x005FCA2C (the rotation 0x005FC9E0): fld [esp+0x28]; fcos; fld [esp+0x28]; fsin
extern "C" __declspec(naked) void SherwoodFixFpuRotate2() {
    __asm {
        fld dword ptr [esp + 0x28]
        call SherwoodFixX87Cos
        fld dword ptr [esp + 0x28]
        call SherwoodFixX87Sin
        pushfd
        inc dword ptr [s_fpuSite + 4]
        popfd
        push 0x005FCA2C
        ret
    }
}
// 0x005FCB6C..0x005FCB74 (the angle 0x005FCA90): fld1; fpatan; fstp dword [esp+0x24]
extern "C" __declspec(naked) void SherwoodFixFpuAngle() {
    __asm {
        fld1
        call SherwoodFixX87Patan
        fstp dword ptr [esp + 0x24]
        pushfd
        inc dword ptr [s_fpuSite + 8]
        popfd
        push 0x005FCB74
        ret
    }
}
// 0x004878E8..0x004878F8: fld [esi+0x6D0]; fcos; fld [esi+0x6D4]; fsin
extern "C" __declspec(naked) void SherwoodFixFpuPhases1() {
    __asm {
        fld dword ptr [esi + 0x6D0]
        call SherwoodFixX87Cos
        fld dword ptr [esi + 0x6D4]
        call SherwoodFixX87Sin
        pushfd
        inc dword ptr [s_fpuSite + 12]
        popfd
        push 0x004878F8
        ret
    }
}
// 0x00487914..0x00487924: fld [esi+0x6D8]; fsin; fld [esi+0x6DC]; fcos
extern "C" __declspec(naked) void SherwoodFixFpuPhases2() {
    __asm {
        fld dword ptr [esi + 0x6D8]
        call SherwoodFixX87Sin
        fld dword ptr [esi + 0x6DC]
        call SherwoodFixX87Cos
        pushfd
        inc dword ptr [s_fpuSite + 16]
        popfd
        push 0x00487924
        ret
    }
}
// 0x004A17AE..0x004A17B6 (the archer's aim): fld [esp+0x54]; fptan; fstp st(0)
extern "C" __declspec(naked) void SherwoodFixFpuAimTan() {
    __asm {
        fld dword ptr [esp + 0x54]
        call SherwoodFixX87Tan
        pushfd
        inc dword ptr [s_fpuSite + 20]
        popfd
        push 0x004A17B6
        ret
    }
}

// "co fpu selftest" (Coop::Fpu::SelfTest): no frame, so every register is free to be set and checked
static double s_stX, s_stY, s_stOut[6];
static uint32_t s_stRegsBad, s_stFlagsBad;
static uint16_t s_stSw0, s_stSw1;
extern "C" __declspec(naked) void SherwoodFixFpuSelfTestAsm() {
    __asm {
        pushad
        fnstsw word ptr [s_stSw0]
        mov ebx, 0x11111111
        mov ecx, 0x22222222
        mov edx, 0x33333333
        mov esi, 0x44444444
        mov edi, 0x55555555
        stc
        fld qword ptr [s_stX]
        mov eax, 0x006432E0
        call eax
        fstp qword ptr [s_stOut]
        fld qword ptr [s_stY]
        fld qword ptr [s_stX]
        mov eax, 0x00643030
        call eax
        fstp qword ptr [s_stOut + 8]
        fld qword ptr [s_stX]
        call SherwoodFixX87Tan
        fstp qword ptr [s_stOut + 16]
        fld qword ptr [s_stY]
        fld qword ptr [s_stX]
        call SherwoodFixX87Patan
        fstp qword ptr [s_stOut + 24]
        fld qword ptr [s_stX]
        call SherwoodFixX87Sin
        fstp qword ptr [s_stOut + 32]
        fld qword ptr [s_stX]
        call SherwoodFixX87Cos
        fstp qword ptr [s_stOut + 40]
        fnstsw word ptr [s_stSw1]
        setnc al
        movzx eax, al
        mov dword ptr [s_stFlagsBad], eax
        xor eax, eax
        cmp ebx, 0x11111111
        setne al
        cmp ecx, 0x22222222
        setne ah
        or al, ah
        cmp edx, 0x33333333
        setne ah
        or al, ah
        cmp esi, 0x44444444
        setne ah
        or al, ah
        cmp edi, 0x55555555
        setne ah
        or al, ah
        movzx eax, al
        mov dword ptr [s_stRegsBad], eax
        popad
        ret
    }
}

// "co fpu bench" (Coop::Fpu::Bench): ecx sines of s_bnX by the x87 instruction / by the site's helper (the registers and
// the flags kept, MXCSR, the software function), the results to s_bnR
static double s_bnX, s_bnR;
extern "C" __declspec(naked) void SherwoodFixFpuBenchHw() {
    __asm {
    hw_next:
        fld qword ptr [s_bnX]
        fsin
        fstp qword ptr [s_bnR]
        dec ecx
        jnz hw_next
        ret
    }
}
extern "C" __declspec(naked) void SherwoodFixFpuBenchSoft() {
    __asm {
    soft_next:
        fld qword ptr [s_bnX]
        call SherwoodFixX87Sin
        fstp qword ptr [s_bnR]
        dec ecx
        jnz soft_next
        ret
    }
}

namespace Coop::Fpu {
namespace {

// a jump over whole instructions (no jump of the game lands inside: tools\out\coop\net1, checked 2026-12-10)
bool PatchJump(const char* name, uintptr_t at, const uint8_t* expect, size_t len, void* to) {
    if (std::memcmp(reinterpret_cast<const void*>(at), expect, len) != 0) {
        Logger::Warn("Coop: fpu - %s @ 0x%08X: other bytes there - left to the x87.", name, static_cast<unsigned>(at));
        return false;
    }
    uint8_t b[16];
    std::memset(b, 0x90, sizeof(b));
    b[0] = 0xE9;
    const int32_t rel = static_cast<int32_t>(reinterpret_cast<uintptr_t>(to) - (at + 5));
    std::memcpy(b + 1, &rel, 4);
    return Memory::PatchBytes(at, b, len);
}

// "fld qword [constant]; f<op>" -> "fld qword [our constant]" and nops
bool PatchConstant(const char* name, uintptr_t at, const uint8_t* expect, size_t len, const double* value) {
    if (std::memcmp(reinterpret_cast<const void*>(at), expect, len) != 0) {
        Logger::Warn("Coop: fpu - %s @ 0x%08X: other bytes there - left to the x87.", name, static_cast<unsigned>(at));
        return false;
    }
    uint8_t b[16];
    std::memset(b, 0x90, sizeof(b));
    b[0] = 0xDD;
    b[1] = 0x05;
    const uint32_t a = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(value));
    std::memcpy(b + 2, &a, 4);
    return Memory::PatchBytes(at, b, len);
}

// ---- "co fpu test": against the x87 of this processor (the harness's thread) ---------------------------------------------
double HwSin(double x) { double r; __asm { fld x } __asm { fsin } __asm { fstp r } return r; }
double HwCos(double x) { double r; __asm { fld x } __asm { fcos } __asm { fstp r } return r; }
double HwTan(double x) { double r; __asm { fld x } __asm { fptan } __asm { fstp st(0) } __asm { fstp r } return r; }
double HwAtan2(double y, double x) { double r; __asm { fld y } __asm { fld x } __asm { fpatan } __asm { fstp r } return r; }
double HwLog2(double x) { double r; __asm { fld1 } __asm { fld x } __asm { fyl2x } __asm { fstp r } return r; }

uint64_t Ulps(double a, double b) {
    if (a == b || (IsNan(a) && IsNan(b))) return 0;
    if (IsNan(a) || IsNan(b)) return ~0ULL;
    int64_t ia = static_cast<int64_t>(Bits(a)), ib = static_cast<int64_t>(Bits(b));
    if (ia < 0) ia = static_cast<int64_t>(0x8000000000000000ULL) - ia;
    if (ib < 0) ib = static_cast<int64_t>(0x8000000000000000ULL) - ib;
    return static_cast<uint64_t>(ia > ib ? ia - ib : ib - ia);
}

struct Worst { uint64_t ulps = 0; double absErr = 0, at = 0, at2 = 0; };
void Note(Worst& w, double soft, double hw, double a, double b = 0) {
    const uint64_t u = Ulps(soft, hw);
    const double e = Abs(soft - hw);
    if (u > w.ulps) { w.ulps = u; w.at = a; w.at2 = b; }
    if (e > w.absErr) w.absErr = e;
}

void Test(char* out, size_t size) {
    Csr csr;
    Worst s, c, t, a, l, ac;
    const int n = 20001;
    for (int i = 0; i < n; ++i) {
        const double x = -20.0 + 40.0 * i / (n - 1);
        Note(s, Sin(x), HwSin(x), x);
        Note(c, Cos(x), HwCos(x), x);
        if (Abs(HwCos(x)) > 1e-3) Note(t, Tan(x), HwTan(x), x);   // away from the poles (ulps grow without meaning there)
    }
    for (int i = 0; i < 201; ++i) {
        for (int j = 0; j < 201; ++j) {
            const double y = -3.0 + 6.0 * i / 200, x = -3.0 + 6.0 * j / 200;
            Note(a, Atan2(y, x), HwAtan2(y, x), y, x);
        }
    }
    for (int i = 0; i < n; ++i) {
        const double x = -1.0 + 2.0 * i / (n - 1);
        Note(ac, Acos(x), HwAtan2(Sqrt((1.0 + x) * (1.0 - x)), x), x);
    }
    for (int i = 1; i <= n; ++i) {
        const double x = static_cast<double>(i) * 0.37;
        Note(l, Log2(x), HwLog2(x), x);
    }
    std::snprintf(out, size, "ok fpu test (this PC's x87 as the reference; ulps of double, the largest absolute error): sin %llu (%.3g at %.6g) cos %llu (%.3g at %.6g) "
                  "tan %llu (%.3g at %.6g) atan2 %llu (%.3g at %.4g,%.4g) acos %llu (%.3g at %.6g) log2 %llu (%.3g at %.6g); pow(2,10)=%.17g pow(0.5,3.5)=%.17g",
                  static_cast<unsigned long long>(s.ulps), s.absErr, s.at, static_cast<unsigned long long>(c.ulps), c.absErr, c.at,
                  static_cast<unsigned long long>(t.ulps), t.absErr, t.at, static_cast<unsigned long long>(a.ulps), a.absErr, a.at, a.at2,
                  static_cast<unsigned long long>(ac.ulps), ac.absErr, ac.at, static_cast<unsigned long long>(l.ulps), l.absErr, l.at,
                  Pow(2.0, 10.0), Pow(0.5, 3.5));
}

// "co fpu selftest": the game's patched entries (_CIacos, _CIpow) and the helpers called as the game calls them - their
// results against the functions called directly, the general registers and the carry flag (set before, compared after)
// and the x87 stack's top (SherwoodFixFpuSelfTestAsm, above the namespace)
void SelfTest(char* out, size_t size) {
    uint16_t cw = 0;
    __asm { fnstcw cw }
    const unsigned csr = _mm_getcsr();
    s_stX = 0.3;
    s_stY = 2.5;
    SherwoodFixFpuSelfTestAsm();
    Csr guard;
    const double x = s_stX, y = s_stY;
    const double direct[6] = {Acos(x), Pow(y, x), Tan(x), Atan2(y, x), Sin(x), Cos(x)};
    static const char* const kName[6] = {"acos", "pow", "tan", "atan2", "sin", "cos"};
    char diff[200] = "";
    size_t dp = 0;
    for (int i = 0; i < 6; ++i) {
        if (Bits(s_stOut[i]) == Bits(direct[i])) continue;
        const int w = std::snprintf(diff + dp, sizeof(diff) - dp, " %s %016llX/%016llX", kName[i], static_cast<unsigned long long>(Bits(s_stOut[i])),
                                    static_cast<unsigned long long>(Bits(direct[i])));
        if (w > 0 && static_cast<size_t>(w) < sizeof(diff) - dp) dp += static_cast<size_t>(w);
    }
    const bool vals = dp == 0;
    const unsigned top0 = (s_stSw0 >> 11) & 7u, top1 = (s_stSw1 >> 11) & 7u;
    const bool good = vals && !s_stRegsBad && !s_stFlagsBad && top0 == top1;
    std::snprintf(out, size, "%s fpu selftest: values %s (acos(0.3)=%.17g pow(2.5,0.3)=%.17g tan(0.3)=%.17g atan2(2.5,0.3)=%.17g sin=%.17g cos=%.17g), "
                  "registers %s, carry %s, x87 top %s (%u -> %u); this thread: x87 word 0x%04X, MXCSR 0x%04X%s", good ? "ok" : "err",
                  vals ? "equal" : "DIFFERENT", s_stOut[0], s_stOut[1], s_stOut[2], s_stOut[3], s_stOut[4], s_stOut[5], s_stRegsBad ? "CHANGED" : "kept",
                  s_stFlagsBad ? "LOST" : "kept", top0 == top1 ? "balanced" : "UNBALANCED", top0, top1, static_cast<unsigned>(cw), csr, diff);
}

// "co fpu bench": what one sine costs as the game's sites pay it - the x87 instruction against the site's helper with the
// software function - for a small and a large argument (the counters of "co fpu" grow by the helper's calls)
double BenchNs(void (*fn)(), double x, int n) {
    s_bnX = x;
    LARGE_INTEGER f, t0, t1;
    QueryPerformanceFrequency(&f);
    QueryPerformanceCounter(&t0);
    __asm {
        mov ecx, n
        call fn
    }
    QueryPerformanceCounter(&t1);
    return static_cast<double>(t1.QuadPart - t0.QuadPart) * 1e9 / static_cast<double>(f.QuadPart) / n;
}

void Bench(char* out, size_t size) {
    const int n = 1000000;
    BenchNs(&SherwoodFixFpuBenchHw, 0.7, n / 10);    // warm-up
    BenchNs(&SherwoodFixFpuBenchSoft, 0.7, n / 10);
    const double hwSmall = BenchNs(&SherwoodFixFpuBenchHw, 0.7, n), swSmall = BenchNs(&SherwoodFixFpuBenchSoft, 0.7, n);
    const double hwLarge = BenchNs(&SherwoodFixFpuBenchHw, 15.3, n), swLarge = BenchNs(&SherwoodFixFpuBenchSoft, 15.3, n);
    std::snprintf(out, size, "ok fpu bench: one sine - the x87 fsin %.1f ns (x=0.7) / %.1f ns (x=15.3); the site's helper with the software "
                  "function %.1f / %.1f ns (%d calls each)", hwSmall, hwLarge, swSmall, swLarge, n);
}

bool Verbs(const char* verb, const char* args, char* out, size_t size) {
    if (std::strcmp(verb, "fpu") != 0) return false;
    if (args && !std::strcmp(args, "test")) { Test(out, size); return true; }
    if (args && !std::strcmp(args, "selftest")) { SelfTest(out, size); return true; }
    if (args && !std::strcmp(args, "bench")) { Bench(out, size); return true; }
    Describe(out, size);
    return true;
}

} // namespace

void Describe(char* out, size_t size) {
    std::snprintf(out, size, "ok fpu sites=%d (%s) calls sin=%u cos=%u tan=%u atan2=%u acos=%u pow=%u; runs rotate=%u rotate2=%u angle=%u "
                  "phases1=%u phases2=%u aim=%u", g_sites, g_siteList, g_n.sin, g_n.cos, g_n.tan, g_n.atan2, g_n.acos, g_n.pow, s_fpuSite[0],
                  s_fpuSite[1], s_fpuSite[2], s_fpuSite[3], s_fpuSite[4], s_fpuSite[5]);
}

bool Install() {
    if (g_installed) return true;
    g_installed = true;
    double c05 = 0.0, c03 = 0.0;                          // the game's constants: 0.5 (fcos) and 0.30000001192092896 (fptan)
    std::memcpy(&c05, reinterpret_cast<const void*>(0x006774B8), sizeof(c05));
    std::memcpy(&c03, reinterpret_cast<const void*>(0x00677B60), sizeof(c03));
    g_cos05 = Cos(c05);
    g_tan03 = Tan(c03);

    static const uint8_t kRotate[] = {0xD9, 0x44, 0x24, 0x04, 0xD9, 0xFE, 0xD9, 0x44, 0x24, 0x04, 0xD9, 0xFF};
    static const uint8_t kRotate2[] = {0xD9, 0x44, 0x24, 0x28, 0xD9, 0xFF, 0xD9, 0x44, 0x24, 0x28, 0xD9, 0xFE};
    static const uint8_t kAngle[] = {0xD9, 0xE8, 0xD9, 0xF3, 0xD9, 0x5C, 0x24, 0x24};
    static const uint8_t kPhases1[] = {0xD9, 0x86, 0xD0, 0x06, 0x00, 0x00, 0xD9, 0xFF, 0xD9, 0x86, 0xD4, 0x06, 0x00, 0x00, 0xD9, 0xFE};
    static const uint8_t kPhases2[] = {0xD9, 0x86, 0xD8, 0x06, 0x00, 0x00, 0xD9, 0xFE, 0xD9, 0x86, 0xDC, 0x06, 0x00, 0x00, 0xD9, 0xFF};
    static const uint8_t kAim[] = {0xD9, 0x44, 0x24, 0x54, 0xD9, 0xF2, 0xDD, 0xD8};
    static const uint8_t kCos05[] = {0xDD, 0x05, 0xB8, 0x74, 0x67, 0x00, 0xD9, 0xFF};
    static const uint8_t kTan03[] = {0xDD, 0x05, 0x60, 0x7B, 0x67, 0x00, 0xD9, 0xF2, 0xDD, 0xD8};
    static const uint8_t kAcos[] = {0x83, 0xEC, 0x08, 0xDD, 0x14, 0x24};
    static const uint8_t kPow[] = {0x83, 0xEC, 0x10, 0xD9, 0xC9, 0xDD, 0x1C, 0x24};
    struct Site { const char* name; bool ok; };
    const Site sites[] = {
        {"rotate", PatchJump("the rotation's sin / cos", 0x005FC9AC, kRotate, sizeof(kRotate), reinterpret_cast<void*>(&SherwoodFixFpuRotate))},
        {"rotate2", PatchJump("the second rotation's cos / sin", 0x005FCA20, kRotate2, sizeof(kRotate2), reinterpret_cast<void*>(&SherwoodFixFpuRotate2))},
        {"angle", PatchJump("the angle between vectors (fpatan)", 0x005FCB6C, kAngle, sizeof(kAngle), reinterpret_cast<void*>(&SherwoodFixFpuAngle))},
        {"phases1", PatchJump("the four phases' cos / sin (1)", 0x004878E8, kPhases1, sizeof(kPhases1), reinterpret_cast<void*>(&SherwoodFixFpuPhases1))},
        {"phases2", PatchJump("the four phases' sin / cos (2)", 0x00487914, kPhases2, sizeof(kPhases2), reinterpret_cast<void*>(&SherwoodFixFpuPhases2))},
        {"aim", PatchJump("the archer's aim (fptan)", 0x004A17AE, kAim, sizeof(kAim), reinterpret_cast<void*>(&SherwoodFixFpuAimTan))},
        {"cos05", PatchConstant("cos 0.5", 0x004864DB, kCos05, sizeof(kCos05), &g_cos05)},
        {"tan03", PatchConstant("tan 0.3", 0x0047B958, kTan03, sizeof(kTan03), &g_tan03)},
        {"acos", PatchJump("the CRT's _CIacos", 0x006432E0, kAcos, sizeof(kAcos), reinterpret_cast<void*>(&SherwoodFixX87Acos))},
        {"pow", PatchJump("the CRT's _CIpow", 0x00643030, kPow, sizeof(kPow), reinterpret_cast<void*>(&SherwoodFixX87Pow))},
    };
    size_t pos = 0;
    for (const Site& s : sites) {
        if (s.ok) ++g_sites;
        const int w = std::snprintf(g_siteList + pos, sizeof(g_siteList) - pos, "%s%s%s", pos ? " " : "", s.ok ? "" : "!", s.name);
        if (w > 0 && static_cast<size_t>(w) < sizeof(g_siteList) - pos) pos += static_cast<size_t>(w);
    }
    AddCommands("coop_fpu", &Verbs);
    const int total = static_cast<int>(sizeof(sites) / sizeof(sites[0]));
    Logger::Info("Coop: fpu - the game's x87 sin / cos / tan / atan / acos / pow through deterministic software (the same bits on "
                 "every processor): %d of %d sites (%s); cos 0.5 = %.17g, tan 0.3 = %.17g.", g_sites, total, g_siteList, g_cos05, g_tan03);
    if (g_sites != total)
        Logger::Error("Coop: fpu - %d site(s) left to the x87: two different processors can still diverge there.", total - g_sites);
    return g_sites == total;
}

} // namespace Coop::Fpu
#endif
