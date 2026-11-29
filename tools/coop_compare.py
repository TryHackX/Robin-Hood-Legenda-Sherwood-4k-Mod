#!/usr/bin/env python3
"""coop_compare.py - compare two co-op probe runs tick by tick (src\\coop_probe.h).

  python tools/coop_compare.py NAME A B       e.g.  coop_compare.py c1 rec play1
      reads tools/out/harness/coop_NAME_A_hash.txt / _dump.txt and the same for B

  Two folders (two instances of the laboratory, tools\\coop_lab.ps1 -Verdict):
  python tools/coop_compare.py NAME A B --dir-a coopmirror/A/tools/out/harness --dir-b coopmirror/B/tools/out/harness
      --dir DIR          both runs in DIR (instead of tools/out/harness)
      --dir-a / --dir-b  the folder of run A / of run B
      --name-b NAME2     run B belongs to another session name
      --verdict          the last line is the verdict:  PASS  |  FAIL tick N  |  SHORT K (fewer than --min-ticks
                         common ticks, or no hash file); exit code 0 / 1 / 2
      --min-ticks N      ticks both runs must have for a verdict (default 1)
      --keys a,b,..      the per-tick fields that must be equal (default: all,humans,holdrand,logic,n,ctr - the state
                         hashes, the generator, the logic's rand() count, the element count, the creation counters;
                         render / sound / soundcode / ev are printed but depend on drawn frames and on live input)
      --brief            only the per-field lines and the verdict
      --cosmetic-ok      a tick where only the state hashes (all, humans) differ counts as equal when both runs have
                         that tick's element dump and the dumps differ only in the drawn-frame fade (COSMETIC below:
                         the selection fade is stepped by every draw of a character on the screen, so a replay whose
                         camera shows a hero a few ticks earlier or later differs there). Needs dumps of those ticks:
                         "coop dumpevery 1" in both runs (coop_lab.ps1 -DumpEvery 1; -Mutual does it)

Prints how many ticks both runs have, the first tick where the state hash of all elements, of the
humans only, the rand() generator state or the rand() call counts differ, and - from the element
dumps (every 50 ticks) - which elements differ first and in which fields.
"""
import argparse
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
HARNESS = os.path.join(HERE, 'out', 'harness')

# the human fields of a dump line, in the order of kHumanFields in src\coop_probe.cpp (since 2026-11-19 01:00)
HUMAN_FIELDS = [
    (0x10C, 4), (0x110, 1), (0x114, 4), (0x118, 1), (0x119, 1), (0x124, 4), (0x13C, 1), (0x140, 4), (0x144, 4),
    (0x148, 1), (0x149, 1), (0x14C, 4), (0x160, 4), (0x164, 1), (0x165, 1), (0x16C, 2), (0x16E, 1), (0x16F, 1),
    (0x1A4, 1), (0x1C8, 2), (0x1CA, 2), (0x1CC, 2), (0x1CE, 1), (0x1D0, 8), (0x1DC, 0x10), (0x230, 4), (0x234, 4),
    (0x238, 4), (0x23C, 2), (0x23E, 1), (0x23F, 1), (0x240, 2), (0x288, 1), (0x289, 1), (0x28A, 2), (0x28C, 4),
    (0x47C, 1), (0x480, 4), (0x484, 4), (0x488, 2), (0x48A, 1), (0x48C, 4), (0x490, 1), (0x492, 2), (0x494, 2),
    (0x496, 1), (0x497, 1),
]
# drawn-frame effects kept in human fields: the selection fade +0x480/+0x488/+0x48A/+0x48C is stepped by the
# logic (0x0047A8A0) AND by every draw of the character (PC 0x00491645, NPC 0x00486AEF..) - extra frames change it
COSMETIC = {0x480, 0x488, 0x48A, 0x48C}


def parse_element(line):
    """id -> dict of comparable values (simple fields + human fields by offset)"""
    p = line.split()
    out = {}
    hexs = ''
    for tok in p[1:]:
        if '=' in tok:
            k, v = tok.split('=', 1)
            if k != 'h':
                out[k] = v
        elif tok.count('.') > 10:
            hexs = tok
    if hexs:
        for (off, size), val in zip(HUMAN_FIELDS, hexs.split('.')):
            out[f'+0x{off:X}'] = val
    return out


def load_hash(path):
    rows = {}
    with open(path, 'r', encoding='latin1') as f:
        for line in f:
            if line.startswith('#'):
                continue
            p = line.split()
            if len(p) < 4:
                continue
            tick = int(p[0])
            kv = {}
            for tok in p[4:]:
                if '=' in tok:
                    k, v = tok.split('=', 1)
                    kv[k] = v
            rows[tick] = {'all': p[1], 'humans': p[2], 'holdrand': p[3], **kv}
    return rows


def load_dump(path):
    dumps = {}
    if not os.path.exists(path):
        return dumps
    cur = None
    with open(path, 'r', encoding='latin1') as f:
        for line in f:
            if line.startswith('== tick'):
                cur = int(line.split()[2])
                dumps[cur] = {}
                continue
            if cur is None:
                continue
            p = line.split()
            ident = next((t for t in p if t.startswith('id=')), None)
            if ident:
                dumps[cur][ident] = line.rstrip('\n')
    return dumps


def first_diff(a, b, key, ticks):
    for t in ticks:
        if a[t].get(key) != b[t].get(key):
            return t
    return None


VERDICT_KEYS = ['all', 'humans', 'holdrand', 'logic', 'n', 'ctr']
ALL_KEYS = ['all', 'humans', 'holdrand', 'logic', 'render', 'sound', 'soundcode', 'ev', 'n', 'ctr']


def main():
    ap = argparse.ArgumentParser(add_help=False)
    ap.add_argument('name', nargs='?')
    ap.add_argument('ta', nargs='?')
    ap.add_argument('tb', nargs='?')
    ap.add_argument('--dir')
    ap.add_argument('--dir-a')
    ap.add_argument('--dir-b')
    ap.add_argument('--name-b')
    ap.add_argument('--verdict', action='store_true')
    ap.add_argument('--min-ticks', type=int, default=1)
    ap.add_argument('--keys', default=','.join(VERDICT_KEYS))
    ap.add_argument('--brief', action='store_true')
    ap.add_argument('--cosmetic-ok', action='store_true')
    ap.add_argument('-h', '--help', action='store_true')
    args = ap.parse_args()
    if args.help or not (args.name and args.ta and args.tb):
        print(__doc__)
        return 2
    ta, tb = args.ta, args.tb
    dir_a = args.dir_a or args.dir or HARNESS
    dir_b = args.dir_b or args.dir or HARNESS
    base_a = os.path.join(dir_a, f'coop_{args.name}_{ta}')
    base_b = os.path.join(dir_b, f'coop_{args.name_b or args.name}_{tb}')
    keys = [k for k in args.keys.split(',') if k]
    two = os.path.normcase(os.path.abspath(dir_a)) != os.path.normcase(os.path.abspath(dir_b))
    la, lb = (f'{ta}@A', f'{tb}@B') if two and ta == tb else (ta, tb)
    if two or args.dir:
        print(f'{la}: {base_a}_hash.txt')
        print(f'{lb}: {base_b}_hash.txt')
    missing = [p for p in (base_a + '_hash.txt', base_b + '_hash.txt') if not os.path.exists(p)]
    if missing:
        print('no hash file: ' + '; '.join(missing))
        if args.verdict:
            print('SHORT 0')
        return 2
    a, b = load_hash(base_a + '_hash.txt'), load_hash(base_b + '_hash.txt')
    ticks = sorted(set(a) & set(b))
    print(f'{la}: {len(a)} ticks, {lb}: {len(b)} ticks, common: {len(ticks)} (0..{ticks[-1] if ticks else -1})')
    if not ticks:
        if args.verdict:
            print('SHORT 0')
        return 2
    result = {}
    for key in ALL_KEYS:
        result[key] = first_diff(a, b, key, ticks)
        t = result[key]
        mark = '*' if key in keys else ' '
        if t is None:
            print(f' {mark}{key:9s}: identical in all {len(ticks)} common ticks')
        else:
            print(f' {mark}{key:9s}: first differs at tick {t}: {a[t].get(key)} vs {b[t].get(key)}')
    bad = [result[k] for k in keys if result.get(k) is not None]
    # ticks must be the session's own, from 0 and without holes: a hole would hide the tick that differs
    holes = ticks[-1] + 1 - len(ticks) if ticks[0] == 0 else -1
    if holes:
        print(f'  ticks are not 0..N without holes (first {ticks[0]}, missing {holes})')
    real = min(bad) if bad else None
    if bad and args.cosmetic_ok:
        real = cosmetic_check(a, b, keys, ticks, base_a + '_dump.txt', base_b + '_dump.txt')
    if not args.brief:
        details(base_a, base_b, la, lb, ticks)
    if not args.verdict:
        return 0
    if real is not None:
        print(f'FAIL tick {real}')
        return 1
    if holes or len(ticks) < args.min_ticks:
        print(f'SHORT {len(ticks)}')
        return 2
    print('PASS')
    return 0


def dumps_equal(ea, eb, ignore):
    """two element dumps of one tick: the same elements, the same fields except the offsets in ignore"""
    if set(ea) != set(eb):
        return False
    for ident in ea:
        pa, pb = parse_element(ea[ident]), parse_element(eb[ident])
        for k in set(pa) | set(pb):
            if pa.get(k) != pb.get(k) and not (k.startswith('+0x') and int(k[1:], 16) in ignore):
                return False
    return True


def cosmetic_check(a, b, keys, ticks, dump_a, dump_b):
    """--cosmetic-ok: a tick whose only differing verdict fields are the state hashes (all, humans) counts as equal
    when both runs have an element dump of that tick and the dumps differ in nothing but the drawn-frame fade
    (COSMETIC). Returns the first tick that is NOT explained that way, or None. Prints what it found."""
    da, db = load_dump(dump_a), load_dump(dump_b)
    cosmetic = []
    for t in ticks:
        diff = [k for k in keys if a[t].get(k) != b[t].get(k)]
        if not diff:
            continue
        if set(diff) <= {'all', 'humans'} and t in da and t in db and dumps_equal(da[t], db[t], COSMETIC):
            cosmetic.append(t)
            continue
        if cosmetic:
            print(f'  cosmetic only before it: {len(cosmetic)} ticks ({cosmetic[0]}..{cosmetic[-1]})')
        why = ('the element dumps of this tick differ beyond the drawn-frame fade' if t in da and t in db
               else 'no element dump of this tick in both runs (record and replay with "coop dumpevery 1" to tell a '
                    'cosmetic difference)') if set(diff) <= {'all', 'humans'} else 'not a state hash only'
        print(f'  tick {t}: {",".join(diff)} differ - {why}')
        return t
    if cosmetic:
        spans, start, prev = [], cosmetic[0], cosmetic[0]
        for t in cosmetic[1:] + [None]:
            if t is not None and t == prev + 1:
                prev = t
                continue
            spans.append(f'{start}..{prev}' if prev != start else f'{start}')
            if t is not None:
                start = prev = t
        print(f'  cosmetic only: {len(cosmetic)} ticks ({", ".join(spans[:12])}{" ..." if len(spans) > 12 else ""}) - the '
              f'state hashes differ, the element dumps of those ticks only in the drawn-frame fade '
              f'(+0x480/+0x488/+0x48A/+0x48C); generator, logic rand() count, elements and counters equal')
    return None


def details(base_a, base_b, ta, tb, ticks):
    base_a += '_'
    base_b += '_'
    da, db = load_dump(base_a + 'dump.txt'), load_dump(base_b + 'dump.txt')
    common = sorted(set(da) & set(db))
    for label, ignore in (('all fields', set()), ('without the drawn-frame fade', COSMETIC)):
        first = None
        cosmetic_only = 0
        for t in common:
            ea, eb = da[t], db[t]
            diffs = []
            for ident in sorted(set(ea) | set(eb), key=lambda s: int(s[3:])):
                if ident not in ea or ident not in eb:
                    diffs.append((ident, ['missing']))
                    continue
                pa, pb = parse_element(ea[ident]), parse_element(eb[ident])
                keys = [k for k in pa if pa.get(k) != pb.get(k) and not (k.startswith('+0x') and int(k[1:], 16) in ignore)]
                if keys:
                    diffs.append((ident, [f'{k}: {pa.get(k)} -> {pb.get(k)}' for k in keys]))
            if diffs:
                first = (t, diffs)
                break
        if first is None:
            print(f'\nelement dumps ({label}): identical at all {len(common)} common dump ticks'
                  + (f' ({common[0]}..{common[-1]})' if common else ''))
        else:
            t, diffs = first
            print(f'\nelement dumps ({label}): first difference at tick {t}, {len(diffs)} elements:')
            for ident, keys in diffs[:10]:
                print(f'  {ident}: ' + '; '.join(keys)[:300])
    # rand() call logs: "tick ctx caller value", ctx lower case = shared generator, upper case = isolated
    ra, rb = base_a + 'rand.txt', base_b + 'rand.txt'
    if os.path.exists(ra) and os.path.exists(rb):
        last = min(ticks[-1], max(ticks))

        def shared(path):
            rows = []
            with open(path, 'r', encoding='latin1') as f:
                for line in f:
                    p = line.split()
                    if len(p) == 4 and p[1].islower() and int(p[0]) <= last:
                        rows.append(p)
            return rows
        sa, sb = shared(ra), shared(rb)
        n = min(len(sa), len(sb))
        k = next((i for i in range(n) if sa[i] != sb[i]), None)
        if k is None:
            print(f'\nshared-generator rand() calls: {len(sa)} vs {len(sb)} up to tick {last}, identical over the first {n}')
        else:
            print(f'\nshared-generator rand() calls part at call #{k} (tick {sa[k][0]} vs {sb[k][0]}):')
            for i in range(max(0, k - 6), min(n, k + 6)):
                mark = '>>' if i >= k and sa[i] != sb[i] else '  '
                print(f'  {mark} {ta}: {" ".join(sa[i]):28s}   {tb}: {" ".join(sb[i])}')
    # RHOrder creations: "tick ctx kind callers..."
    oa, ob = base_a + 'orders.txt', base_b + 'orders.txt'
    if os.path.exists(oa) and os.path.exists(ob):
        last = ticks[-1]

        def orders(path):
            with open(path, 'r', encoding='latin1') as f:
                return [line.split() for line in f if line.split() and int(line.split()[0]) <= last]
        xa, xb = orders(oa), orders(ob)
        n = min(len(xa), len(xb))
        k = next((i for i in range(n) if xa[i] != xb[i]), None)
        if k is None:
            print(f'\nRHOrder creations: {len(xa)} vs {len(xb)} up to tick {last}, identical over the first {n}')
        else:
            print(f'\nRHOrder creations part at #{k} (tick {xa[k][0]} vs {xb[k][0]}):')
            for i in range(max(0, k - 4), min(n, k + 5)):
                mark = '>>' if i >= k and xa[i] != xb[i] else '  '
                print(f'  {mark} {ta}: {" ".join(xa[i]):40s}   {tb}: {" ".join(xb[i])}')


if __name__ == '__main__':
    sys.exit(main())
