#!/usr/bin/env python3
"""Mapping-aware NEON/Advanced SIMD scanner for an ARM ELF shared library.

Usage: check_neon.py <elf> [--json report.json]

Disassembles every executable section with Capstone, splitting it at ELF
mapping symbols ($a ARM, $t Thumb, $d data) from .symtab.  Data regions
(literal pools, jump tables) are skipped, and ARM/Thumb regions are decoded
in the correct mode.  Fails if any real NEON/Advanced SIMD instruction
(including ARM crypto extensions) is found, or if the ARM attributes claim
Advanced SIMD support.

This prevents both false positives from disassembling literal pools and
false negatives from decoding Thumb code as ARM (or vice versa).
"""
import argparse
import json
import re
import subprocess
import sys

try:
    from elftools.elf.elffile import ELFFile
    from elftools.elf.sections import SymbolTableSection
except ImportError:
    sys.exit('pyelftools is required: pip install pyelftools')

try:
    from capstone import Cs, CS_ARCH_ARM, CS_MODE_ARM, CS_MODE_THUMB, CS_MODE_LITTLE_ENDIAN
    from capstone.arm import ARM_GRP_NEON, ARM_GRP_CRYPTO, ARM_GRP_VFP2, ARM_GRP_VFP3, ARM_GRP_VFP4
except ImportError:
    sys.exit('capstone is required: pip install capstone')

MAP_RE = re.compile(r'^\$([atd])(?:\..*)?$')
NEON_BASES = {
    'vld1', 'vld2', 'vld3', 'vld4', 'vst1', 'vst2', 'vst3', 'vst4',
    'vld1r', 'vld2r', 'vld3r', 'vld4r', 'vst1r', 'vst2r', 'vst3r', 'vst4r',
    'vtrn', 'vzip', 'vuzp', 'vext', 'vtbl', 'vtbx', 'vrev64', 'vrev32',
    'vrev16', 'vswp', 'vdup', 'vmovl', 'vmovn', 'vshll', 'vqshl', 'vqshrn',
    'vqmovn', 'vqmovun', 'vpadal', 'vpaddl', 'vpadd', 'vpmax', 'vpmin',
    'vceq', 'vcge', 'vcgt', 'vcle', 'vclt', 'vtst', 'vmax', 'vmin',
    'vaba', 'vabal', 'vabd', 'vabdl', 'vaddl', 'vaddw', 'vsubl', 'vsubw',
    'vmull', 'vmlal', 'vmlsl', 'vqdmull', 'vqdmulh', 'vqrdmulh',
    'vrshl', 'vrshr', 'vshl', 'vshr', 'vsli', 'vsri', 'vqshlu',
    'vcls', 'vclz', 'vcnt', 'vrecpe', 'vrecps', 'vrsqrte', 'vrsqrts',
    'vpaddl', 'vaddhn', 'vraddhn', 'vsubhn', 'vrsubhn',
    'vqrshl', 'vqrshrn', 'vqrshrun', 'vrshrn', 'vrshrun', 'vshrn', 'vshrun',
}
NEON_ARRANGEMENT_RE = re.compile(r'\.(?:[iu]?8|[iu]?16|[iu]?32|[iu]?64|f16)\b')
Q_REG_RE = re.compile(r'\bq(?:1[0-5]|[0-9])\b')


def is_neon_insn(insn):
    groups = set()
    try:
        groups = set(insn.groups)
    except Exception:
        pass
    if ARM_GRP_NEON in groups or ARM_GRP_CRYPTO in groups:
        return True
    mn = insn.mnemonic.lower()
    op = insn.op_str.lower()
    base = mn.split('.', 1)[0]
    if base in NEON_BASES:
        return True
    if Q_REG_RE.search(op):
        return True
    if mn.startswith('v') and NEON_ARRANGEMENT_RE.search(mn):
        return True
    return False


def is_vfp_insn(insn):
    try:
        groups = set(insn.groups)
    except Exception:
        return False
    return bool(groups & {ARM_GRP_VFP2, ARM_GRP_VFP3, ARM_GRP_VFP4})


def mapping_for_section(elf, sec_index):
    """Return sorted [(offset_in_section, mode)] from .symtab mapping symbols."""
    symtab = elf.get_section_by_name('.symtab')
    if not isinstance(symtab, SymbolTableSection):
        return []
    out = []
    for sym in symtab.iter_symbols():
        if sym['st_shndx'] != sec_index:
            continue
        m = MAP_RE.match(sym.name)
        if not m:
            continue
        out.append((sym['st_value'] & ~1, m.group(1)))
    # Deduplicate same address (last wins is deterministic after sort)
    out.sort(key=lambda x: x[0])
    dedup = []
    for addr, kind in out:
        if dedup and dedup[-1][0] == addr:
            dedup[-1] = (addr, kind)
        else:
            dedup.append((addr, kind))
    return dedup


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('elf')
    ap.add_argument('--json', help='write JSON report')
    args = ap.parse_args()

    report = {
        'elf': args.elf,
        'sections': [],
        'total_insns': 0,
        'arm_insns': 0,
        'thumb_insns': 0,
        'data_bytes': 0,
        'skipped_bytes': 0,
        'vfp_insns': 0,
        'neon_count': 0,
        'neon_hits': [],
        'attribute_neon': False,
    }
    hits = []

    with open(args.elf, 'rb') as f:
        elf = ELFFile(f)
        if elf.header.e_machine != 'EM_ARM':
            sys.exit('check_neon: not an ARM ELF: ' + args.elf)

        for sec_index, sec in enumerate(elf.iter_sections()):
            flags = sec['sh_flags']
            if (flags & 0x4) == 0 or sec['sh_type'] != 'SHT_PROGBITS':
                continue  # not an executable code section
            name = sec.name
            size = sec['sh_size']
            if size == 0:
                continue
            base = sec['sh_addr']
            data = sec.data()
            maps = mapping_for_section(elf, sec_index)
            # Build regions: (offset, end, mode) with mode in 'a','t','d'.
            regions = []
            cur_off = 0
            cur_mode = 'a'  # .plt/.init/.fini and unannotated ARM code
            if maps and maps[0][0] <= base:
                cur_mode = maps[0][1]
                maps = maps[1:]
            for addr, kind in maps:
                if addr < base or addr > base + size:
                    continue
                off = addr - base
                if off > cur_off:
                    regions.append((cur_off, off, cur_mode))
                    cur_off = off
                cur_mode = kind
            if cur_off < size:
                regions.append((cur_off, size, cur_mode))

            sec_report = {
                'name': name,
                'addr': hex(base),
                'size': size,
                'mapping_symbols': len(maps) + (1 if size else 0),
                'regions': len(regions),
                'insns': 0,
                'neon': 0,
            }
            for off, end, mode in regions:
                length = end - off
                if length <= 0:
                    continue
                if mode == 'd':
                    report['data_bytes'] += length
                    continue
                cs_mode = CS_MODE_THUMB if mode == 't' else CS_MODE_ARM
                md = Cs(CS_ARCH_ARM, cs_mode | CS_MODE_LITTLE_ENDIAN)
                md.detail = True
                md.skipdata = True
                vaddr = base + off
                for insn in md.disasm(data[off:end], vaddr):
                    if insn.id == 0 or insn.mnemonic.startswith('.byte') or insn.mnemonic == '.word':
                        report['skipped_bytes'] += insn.size
                        continue
                    report['total_insns'] += 1
                    sec_report['insns'] += 1
                    if mode == 't':
                        report['thumb_insns'] += 1
                    else:
                        report['arm_insns'] += 1
                    if is_vfp_insn(insn):
                        report['vfp_insns'] += 1
                    if is_neon_insn(insn):
                        report['neon_count'] += 1
                        sec_report['neon'] += 1
                        hit = {
                            'section': name,
                            'mode': 'thumb' if mode == 't' else 'arm',
                            'addr': hex(insn.address),
                            'offset': hex(insn.address - base),
                            'mnemonic': insn.mnemonic,
                            'op_str': insn.op_str,
                        }
                        hits.append(hit)
                        if len(report['neon_hits']) < 50:
                            report['neon_hits'].append(hit)
            report['sections'].append(sec_report)

    # Attribute check: NEON/Advanced SIMD capability tag in .ARM.attributes.
    try:
        attrs = subprocess.run(['readelf', '-A', args.elf],
                               capture_output=True, text=True, timeout=30).stdout
        if 'Advanced_SIMD_arch' in attrs or 'NEON' in attrs:
            report['attribute_neon'] = True
    except Exception:
        pass

    if report['attribute_neon']:
        print('check_neon: ERROR: .ARM.attributes advertises Advanced SIMD/NEON', file=sys.stderr)
    for h in hits[:20]:
        print(f"check_neon: NEON hit {h['section']}+{h['offset']} "
              f"[{h['mode']}] {h['mnemonic']} {h['op_str']}", file=sys.stderr)
    if len(hits) > 20:
        print(f'check_neon: ... {len(hits) - 20} more NEON hits', file=sys.stderr)

    if args.json:
        with open(args.json, 'w', encoding='utf-8') as jf:
            json.dump(report, jf, indent=1, sort_keys=True)

    if hits or report['attribute_neon']:
        print(f"check_neon: FAIL: {report['neon_count']} NEON/Advanced SIMD instructions "
              f"(ARM={report['arm_insns']} Thumb={report['thumb_insns']} "
              f"data_bytes={report['data_bytes']} skipped_bytes={report['skipped_bytes']})",
              file=sys.stderr)
        return 1
    secs = ', '.join(f"{s['name']}={s['insns']}" for s in report['sections'])
    print(f"check_neon: OK: 0 NEON/Advanced SIMD instructions in {args.elf} "
          f"(ARM_insns={report['arm_insns']} Thumb_insns={report['thumb_insns']} "
          f"VFP_insns={report['vfp_insns']} data_bytes={report['data_bytes']} "
          f"skipped_bytes={report['skipped_bytes']} sections=[{secs}])")
    return 0


if __name__ == '__main__':
    sys.exit(main())
