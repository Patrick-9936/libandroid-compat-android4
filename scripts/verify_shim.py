#!/usr/bin/env python3
"""Static verifier for libandroid-compat.so against the API-17 ABI.

Checks:
  * ELF32 little-endian ARM ET_DYN, SONAME libandroid-compat.so.
  * NEEDED is exactly libc.so, libm.so, libdl.so, liblog.so.
  * Both DT_HASH (required by the Android 4.2.2 linker) and DT_GNU_HASH exist.
  * No DT_TEXTREL and no RPATH/RUNPATH.
  * Every provided symbol is exported and carries the default version @@LIBC;
    .gnu.version_d defines LIBC.
  * Exported symbol set equals data/shim-symbols.txt (no accidental exports).
  * Every strong undefined symbol is exported by one of the authoritative
    Android API-17 system libraries in data/api-exports/17/ (libc, libm,
    libdl, liblog, libandroid, libz) or defined by the shim itself.
    Weak undefined symbols are reported.
"""
import argparse
import os
import subprocess
import sys
from collections import defaultdict

try:
    from elftools.elf.elffile import ELFFile
except ImportError:
    sys.exit('pyelftools is required: pip install pyelftools')


def read_symbols(path):
    out = subprocess.check_output(['readelf', '--dyn-syms', '-W', path], text=True)
    defined = {}
    undef_strong = set()
    undef_weak = set()
    for line in out.splitlines():
        parts = line.split()
        if len(parts) < 8 or not parts[0].endswith(':'):
            continue
        bind = parts[4]
        ndx = parts[6]
        name = parts[7]
        if ndx == 'UND':
            base = name.split('@')[0]
            if bind == 'WEAK':
                undef_weak.add(base)
            elif bind in ('GLOBAL', 'GNU_UNIQUE'):
                undef_strong.add(base)
        elif bind in ('GLOBAL', 'WEAK'):
            bits = name.split('@')
            base = bits[0]
            ver = bits[-1] if len(bits) > 1 else ''
            defined[base] = ver
    return defined, undef_strong, undef_weak


def read_version_defs(path):
    out = subprocess.check_output(['readelf', '-V', '-W', path], text=True)
    names = set()
    in_def = False
    for line in out.splitlines():
        if 'Version definition section' in line:
            in_def = True
            continue
        if 'Version needs section' in line or 'Version symbols section' in line:
            in_def = False
        if in_def and 'Name:' in line:
            names.add(line.split('Name:', 1)[1].strip())
    return names


def load_api_exports(api_dir):
    """Load vendored API-17 export lists (*.txt), one symbol per line."""
    per_lib = {}
    for fn in sorted(os.listdir(api_dir)):
        if not fn.endswith('.txt'):
            continue
        lib = fn[:-4]
        syms = set()
        with open(os.path.join(api_dir, fn), 'r', encoding='utf-8', errors='replace') as f:
            for line in f:
                s = line.strip()
                if not s or s.startswith('Type:') or s.startswith('#'):
                    continue
                syms.add(s)
        per_lib[lib] = syms
    return per_lib


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--shim', required=True)
    ap.add_argument('--sysroot', required=True)
    ap.add_argument('--api-exports', required=True, help='API-17 export lists directory (*.txt)')
    ap.add_argument('--expected', required=True, help='expected exported symbol list')
    args = ap.parse_args()

    errors = []
    with open(args.shim, 'rb') as f:
        elf = ELFFile(f)
        hdr = elf.header
        if hdr.e_ident['EI_CLASS'] != 'ELFCLASS32':
            errors.append('not ELF32')
        if hdr.e_ident['EI_DATA'] != 'ELFDATA2LSB':
            errors.append('not little-endian')
        if hdr.e_machine != 'EM_ARM':
            errors.append(f'machine is {hdr.e_machine}, expected EM_ARM')
        if hdr.e_type != 'ET_DYN':
            errors.append(f'type is {hdr.e_type}, expected ET_DYN')

        dynamic = {}
        needed = []
        for seg in elf.iter_segments():
            if seg['p_type'] != 'PT_DYNAMIC':
                continue
            for tag in seg.iter_tags():
                key = tag.entry.d_tag
                if key == 'DT_NEEDED':
                    needed.append(tag.needed)
                elif key == 'DT_SONAME':
                    dynamic['SONAME'] = tag.soname
                elif key in ('DT_HASH', 'DT_GNU_HASH'):
                    dynamic[key] = tag.entry.d_val
                elif key in ('DT_TEXTREL', 'DT_RPATH', 'DT_RUNPATH'):
                    dynamic[key] = getattr(tag, 'rpath', getattr(tag, 'runpath', True))
        load_aligns = [seg['p_align'] for seg in elf.iter_segments() if seg['p_type'] == 'PT_LOAD']

    if dynamic.get('SONAME') != 'libandroid-compat.so':
        errors.append(f'SONAME is {dynamic.get("SONAME")!r}, expected libandroid-compat.so')
    if set(needed) != {'libc.so', 'libm.so', 'libdl.so', 'liblog.so'} or len(needed) != 4:
        errors.append(f'NEEDED is {needed}, expected [libc.so, libm.so, libdl.so, liblog.so]')
    if 'DT_HASH' not in dynamic:
        errors.append('DT_HASH missing (Android 4.2.2 linker needs SysV hash)')
    if 'DT_GNU_HASH' not in dynamic:
        errors.append('DT_GNU_HASH missing')
    if 'DT_TEXTREL' in dynamic:
        errors.append('DT_TEXTREL present')
    if 'DT_RPATH' in dynamic or 'DT_RUNPATH' in dynamic:
        errors.append('RPATH/RUNPATH present')
    if not load_aligns or max(load_aligns) > 0x1000:
        errors.append(f'PT_LOAD alignment too large: {load_aligns}')

    verdefs = read_version_defs(args.shim)
    if 'LIBC' not in verdefs:
        errors.append(f'version definition LIBC missing (found {sorted(verdefs)})')

    defined, undef_strong, undef_weak = read_symbols(args.shim)
    expected = set()
    with open(args.expected, 'r', encoding='utf-8') as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith('#'):
                expected.add(line)
    missing = sorted(expected - set(defined))
    extra = sorted(set(defined) - expected)
    if missing:
        errors.append(f'missing expected exports ({len(missing)}): ' + ', '.join(missing[:20]))
    if extra:
        errors.append(f'unexpected exports ({len(extra)}): ' + ', '.join(extra[:20]))
    unversioned = sorted(name for name in defined if defined[name] != 'LIBC')
    if unversioned:
        errors.append(f'exports without @@LIBC ({len(unversioned)}): ' + ', '.join(unversioned[:20]))

    api_exports = load_api_exports(args.api_exports)
    required_lists = {'libc.so', 'libm.so', 'libdl.so', 'liblog.so', 'libandroid.so', 'libz.so'}
    missing_lists = sorted(required_lists - set(api_exports))
    if missing_lists:
        errors.append('API-17 export lists missing: ' + ', '.join(missing_lists))
    api17_exports = set()
    for syms in api_exports.values():
        api17_exports |= syms
    provided = api17_exports | set(defined)
    unresolved = sorted(undef_strong - provided)
    if unresolved:
        errors.append(f'strong undefined symbols not in API-17 exports ({len(unresolved)}): '
                      + ', '.join(unresolved[:30]))
    unresolved_weak = sorted(undef_weak - provided)
    unexpected_weak = sorted(undef_weak - {'pthread_atfork'})
    if unexpected_weak:
        errors.append('unexpected weak undefined symbols: ' + ', '.join(unexpected_weak))

    if errors:
        for e in errors:
            print('verify_shim: ERROR: ' + e, file=sys.stderr)
        return 1
    print(f'verify_shim: OK: ELF32 ARM ET_DYN soname={dynamic["SONAME"]} '
          f'exports={len(defined)} versioned_exports={len(defined)} verdef=LIBC '
          f'undef_strong={len(undef_strong)} undef_strong_covered={len(undef_strong)} '
          f'undef_strong_uncovered={len(unresolved)} '
          f'undef_weak={sorted(undef_weak)} undef_weak_uncovered={len(unresolved_weak)} '
          f'needed={needed} hash=sysv+gnu api17_exports={len(api17_exports)}')
    return 0


if __name__ == '__main__':
    sys.exit(main())
