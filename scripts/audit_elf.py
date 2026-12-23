#!/usr/bin/env python3
"""Audit ARM ELF binaries against the Android 4.2.2 (API 17) bionic ABI.

Usage:
  audit_elf.py <dir> [--shim libandroid-compat.so] [--fail-on-uncovered]
                     [--json report.json] [--verbose] [--include-tests]

The API-17 symbol list lives in data/api17-symbols.txt (derived from the
NDK r10e platforms/android-17/arch-arm/usr/lib stubs, cross-checked against
AOSP android-4.2.2_r1 bionic sources).

Notes:
  * API-17 bionic has no symbol versioning in its linker, so @LIBC versions
    are ignored on target; only base symbol names matter.
  * Undefined weak symbols are ignored (the linker resolves them to NULL).
  * Undefined global symbols are resolved against the transitive DT_NEEDED
    closure (bundled libraries under <dir>/lib) plus the API-17 system libs.
  * lib/bash/*.so are loadable bash builtins: their undefined symbols are
    additionally resolved against bin/bash's exported symbols.
  * libexec/installed-tests/* are optional ASan-instrumented test helpers
    shipped in the Termux bootstrap; they are excluded unless --include-tests.
"""
import argparse
import json
import os
import sys
from collections import defaultdict

try:
    from elftools.elf.elffile import ELFFile
    from elftools.elf.sections import SymbolTableSection
except ImportError:
    sys.exit("pyelftools is required: pip install pyelftools")


def read_elf(path):
    info = {'needed': [], 'undef': set(), 'defined': set(), 'soname': None,
            'type': None, 'machine': None}
    try:
        with open(path, 'rb') as f:
            if f.read(4) != b'\x7fELF':
                return None
        with open(path, 'rb') as f:
            elf = ELFFile(f)
            info['machine'] = elf.header.e_machine
            if elf.header.e_machine not in ('EM_ARM', 40):
                return None
            info['type'] = elf.header.e_type
            for seg in elf.iter_segments():
                if seg['p_type'] == 'PT_DYNAMIC':
                    for tag in seg.iter_tags():
                        if tag.entry.d_tag == 'DT_NEEDED':
                            info['needed'].append(tag.needed)
                        elif tag.entry.d_tag == 'DT_SONAME':
                            info['soname'] = tag.soname
            syms = None
            for sec in elf.iter_sections():
                if isinstance(sec, SymbolTableSection) and sec.name == '.dynsym':
                    syms = sec
                    break
            if syms is not None:
                for sym in syms.iter_symbols():
                    bind = sym['st_info']['bind']
                    if not sym.name:
                        continue
                    if sym['st_shndx'] != 'SHN_UNDEF':
                        if bind in ('STB_GLOBAL', 'STB_WEAK', 'STB_GNU_UNIQUE'):
                            info['defined'].add(sym.name.split('@')[0])
                    else:
                        if bind == 'STB_GLOBAL':
                            info['undef'].add(sym.name.split('@')[0])
    except Exception as exc:
        return {'error': str(exc), 'needed': [], 'undef': set(), 'defined': set(),
                'soname': None, 'type': None, 'machine': None}
    return info


def load_api17_symbols(path):
    per_lib = defaultdict(set)
    all_syms = set()
    with open(path, 'r', encoding='utf-8') as f:
        for line in f:
            line = line.strip()
            if not line or line.startswith('#'):
                continue
            parts = line.split()
            if len(parts) != 2:
                continue
            lib, sym = parts
            per_lib[lib].add(sym)
            all_syms.add(sym)
    return per_lib, all_syms


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.dirname(here)
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('root', help='directory containing bootstrap/packages ELFs')
    ap.add_argument('--symbols', default=os.path.join(repo, 'data', 'api17-symbols.txt'),
                    help='API-17 symbol list (lib name + symbol per line)')
    ap.add_argument('--shim', help='libandroid-compat.so to verify coverage')
    ap.add_argument('--fail-on-uncovered', action='store_true',
                    help='exit 2 if any missing symbol is not defined by --shim')
    ap.add_argument('--json', help='write JSON report')
    ap.add_argument('--verbose', action='store_true', help='show sample files per symbol')
    ap.add_argument('--include-tests', action='store_true',
                    help='include libexec/installed-tests ASan helpers')
    args = ap.parse_args()

    if not os.path.isfile(args.symbols):
        sys.exit(f"symbol list not found: {args.symbols}")
    _, sys_defs = load_api17_symbols(args.symbols)

    shim_defs = set()
    shim_info = None
    if args.shim:
        shim_info = read_elf(args.shim)
        if shim_info is None:
            sys.exit(f"shim is not an ARM ELF: {args.shim}")
        shim_defs = shim_info['defined']

    root = os.path.abspath(args.root)
    elfs = {}
    for dp, _, fns in os.walk(root):
        for fn in fns:
            p = os.path.join(dp, fn)
            rel = os.path.relpath(p, root)
            if os.path.islink(p):
                continue
            if '/installed-tests/' in '/' + rel and not args.include_tests:
                continue
            try:
                if not os.path.isfile(p) or os.path.getsize(p) < 64:
                    continue
                with open(p, 'rb') as fh:
                    if fh.read(4) != b'\x7fELF':
                        continue
            except OSError:
                continue
            info = read_elf(p)
            if info and info['type']:
                info['rel'] = rel
                elfs[rel] = info

    bundle_lib = {}
    for rel, info in elfs.items():
        if info['type'] == 'ET_DYN':
            for key in filter(None, [info.get('soname'), os.path.basename(rel)]):
                bundle_lib[key] = info

    bash_defs = elfs.get('bin/bash', {}).get('defined', set())
    all_missing = defaultdict(list)
    per_elf = {}

    for rel, info in sorted(elfs.items()):
        if info['type'] == 'ET_REL':
            continue
        closure = set()
        stack = list(info['needed'])
        while stack:
            lib = stack.pop()
            if lib in closure:
                continue
            closure.add(lib)
            if lib in bundle_lib:
                for n in bundle_lib[lib]['needed']:
                    if n not in closure:
                        stack.append(n)
        closure_defs = set(info['defined'])
        if rel.startswith('lib/bash/'):
            closure_defs |= bash_defs
        for lib in closure:
            if lib in bundle_lib:
                closure_defs |= bundle_lib[lib]['defined']
        missing = set()
        for sym in info['undef']:
            if sym in closure_defs or sym in sys_defs:
                continue
            missing.add(sym)
        if missing:
            per_elf[rel] = sorted(missing)
            for sym in missing:
                all_missing[sym].append(rel)

    print(f"Audited {len(elfs)} ARM ELF objects under {root}")
    print(f"API-17 reference symbols: {len(sys_defs)}")
    print(f"Missing (not provided by API-17 or bundled libs): {len(all_missing)}")
    uncovered = []
    for sym in sorted(all_missing):
        files = all_missing[sym]
        if args.shim:
            status = 'SHIM' if sym in shim_defs else 'UNCOVERED'
            if status == 'UNCOVERED':
                uncovered.append(sym)
        else:
            status = ''
        line = f"  {sym:38s} {len(files):3d} files"
        if status:
            line += f"  [{status}]"
        print(line)
        if args.verbose:
            for f in files[:5]:
                print(f"      {f}")
            if len(files) > 5:
                print(f"      ... +{len(files) - 5} more")
    if args.shim:
        print(f"Shim coverage: {len(all_missing) - len(uncovered)}/{len(all_missing)} symbols")
        if uncovered:
            print("Uncovered: " + ", ".join(sorted(uncovered)))
    if args.json:
        report = {
            'root': root,
            'elf_count': len(elfs),
            'api17_symbol_count': len(sys_defs),
            'missing': {k: sorted(v) for k, v in sorted(all_missing.items())},
            'per_elf': per_elf,
            'shim': os.path.abspath(args.shim) if args.shim else None,
            'shim_covered': sorted(set(all_missing) - set(uncovered)) if args.shim else None,
            'shim_uncovered': sorted(uncovered) if args.shim else None,
        }
        with open(args.json, 'w', encoding='utf-8') as f:
            json.dump(report, f, indent=1, sort_keys=True)
        print(f"JSON report: {args.json}")
    if args.fail_on_uncovered and uncovered:
        return 2
    return 0


if __name__ == '__main__':
    sys.exit(main())
