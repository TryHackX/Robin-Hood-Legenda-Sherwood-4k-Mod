#pragma once
#include "coop.h"

#if SHERWOODFIX_COOP
#include <cstddef>
// 1.4.3 (docs\coop\NET1.md #2): the game's x87 TRANSCENDENTAL instructions - fsin, fcos, fptan, fpatan and the CRT's
// _CIacos / _CIpow built on them - are not fixed by IEEE: Intel and AMD processors may give different last bits. The internet
// game of 2026-12-10 (an Intel host, an AMD client) diverged now and then with no command at all (a projectile flew on one
// PC and not on the other), while two instances on one PC never diverge (the lab). Nothing else in the game depends on the
// processor (NET1.md: no SSE estimates, no 3DNow!, the x87 word forced to 0x027F by coop_det at every phase).
// Here every site the game runs goes through software functions made of IEEE additions, multiplications, divisions and
// square roots only (SSE2, MXCSR 0x1F80 while they run): the same bits on every processor. In place at the sites: the
// vector rotations 0x005FC9A0 / 0x005FC9E0 (the second ~100 times a tick on mission 1 with nobody moving, ~350 on HB), the angle
// between vectors 0x005FCA90, the four phases of 0x004878E8, the aim's tangent 0x004A17AE, the constants cos 0.5
// (0x004864DB) and tan 0.3 (0x0047B958), and the entries of _CIacos 0x006432E0 / _CIpow 0x00643030. The texture-size log2
// 0x00506460 (drawing only) stays.
// Installed with co-op ([Coop] Enabled=1) for the whole run - both PCs must have it (the session protocol 11).
namespace Coop::Fpu {
    bool Install();
    void Describe(char* out, size_t size);   // "co fpu": the sites, the helpers' calls; "co fpu test": against the x87;
                                             // "co fpu selftest": the patched entries; "co fpu bench": the cost of a call

    // the deterministic functions (__vectorcall: the result in xmm0 - the compiler then keeps every operation in SSE2,
    // where a result in st(0) let it finish an expression with x87 arithmetic, which hangs on the x87 control word)
    double __vectorcall Sin(double x);
    double __vectorcall Cos(double x);
    double __vectorcall Tan(double x);
    double __vectorcall Atan2(double y, double x);   // fpatan: atan2(st1, st0), the x87's signs and quadrants
    double __vectorcall Acos(double x);              // _CIacos: atan2(sqrt((1 + x)(1 - x)), x)
    double __vectorcall Log2(double x);
    double __vectorcall Pow(double x, double y);     // _CIpow: st1 ^ st0
}
#endif
