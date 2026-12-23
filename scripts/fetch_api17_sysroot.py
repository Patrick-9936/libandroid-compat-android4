#!/usr/bin/env python3
"""Fetch the Android NDK r10e API-17 (Android 4.2.2) ARM sysroot.

Only platforms/android-17/arch-arm/usr/{include,lib} is downloaded from the
official NDK r10e archive using HTTP Range requests, so the ~1.1 GB zip is
never transferred in full.  The extraction layout is:

  <out>/include/...   API-17 headers
  <out>/libc.so ...   API-17 linker stubs (libc, libm, libdl, liblog, ...)

Every extracted entry is checked against the ZIP central-directory CRC32.
Requires only the Python standard library.
"""
import argparse
import concurrent.futures
import os
import struct
import sys
import time
import urllib.request
import zlib

URL = 'https://dl.google.com/android/repository/android-ndk-r10e-linux-x86_64.zip'
PREFIX = 'android-ndk-r10e/platforms/android-17/arch-arm/usr/'
UA = 'libandroid-compat-sysroot-fetch/1.0'


def http_range(url, start, end, retries=6):
    last = None
    for attempt in range(retries):
        try:
            req = urllib.request.Request(
                url,
                headers={
                    'Range': f'bytes={start}-{end}',
                    'User-Agent': UA,
                },
            )
            with urllib.request.urlopen(req, timeout=120) as resp:
                data = resp.read()
            expected = end - start + 1
            if len(data) != expected:
                raise IOError(f'range {start}-{end}: got {len(data)} bytes, expected {expected}')
            return data
        except Exception as exc:  # network errors, short reads, 5xx
            last = exc
            time.sleep(min(8, 0.5 * (2 ** attempt)))
    raise RuntimeError(f'range request failed for {start}-{end}: {last}')


def http_head_size(url):
    req = urllib.request.Request(url, method='HEAD', headers={'User-Agent': UA})
    with urllib.request.urlopen(req, timeout=60) as resp:
        size = int(resp.headers['Content-Length'])
        if size <= 0:
            raise RuntimeError('invalid remote size')
        return size


def read_central_directory(url, size):
    tail_len = min(size, 300000)
    tail = http_range(url, size - tail_len, size - 1)
    pos = tail.rfind(b'PK\x05\x06')
    if pos < 0:
        raise RuntimeError('ZIP end-of-central-directory record not found')
    cd_size, cd_off = struct.unpack('<II', tail[pos + 12:pos + 20])
    if cd_size == 0 or cd_off + cd_size > size:
        raise RuntimeError('invalid ZIP central directory bounds')
    return http_range(url, cd_off, cd_off + cd_size - 1)


def parse_entries(cd):
    entries = []
    pos = 0
    while pos < len(cd):
        if cd[pos:pos + 4] != b'PK\x01\x02':
            raise RuntimeError(f'bad central-directory signature at {pos}')
        (flags, comp, _mt, _md, crc, csize, usize, nlen, elen, clen,
         _disk, _iattr, _eattr, lo) = struct.unpack('<HHHHIIIHHHHHII', cd[pos + 8:pos + 46])
        name = cd[pos + 46:pos + 46 + nlen].decode('ascii')
        pos += 46 + nlen + elen + clen
        if not name.startswith(PREFIX) or name.endswith('/'):
            continue
        rel = name[len(PREFIX):]
        if not (rel.startswith('include/') or rel.startswith('lib/')):
            continue
        if '..' in rel.split('/') or rel.startswith('/'):
            raise RuntimeError(f'unsafe ZIP entry: {name}')
        # Stored (0) or deflate (8) only; NDK zip uses these.
        if comp not in (0, 8):
            raise RuntimeError(f'unsupported compression {comp} for {name}')
        if flags & 0x1:
            raise RuntimeError(f'encrypted ZIP entry: {name}')
        entries.append({
            'name': name,
            'rel': rel,
            'comp': comp,
            'crc': crc,
            'csize': csize,
            'usize': usize,
            'lo': lo,
        })
    return entries


def dest_path(out, rel):
    # Keep the local layout compact: lib/foo -> <out>/foo, include/... -> <out>/include/...
    if rel.startswith('lib/'):
        return os.path.join(out, rel[len('lib/'):])
    return os.path.join(out, rel)


def fetch_one(url, entry, out):
    lo = entry['lo']
    name_len = len(entry['name'].encode('ascii'))
    # Read local header + a generous extra-field window + compressed payload.
    end = lo + 30 + name_len + 1024 + entry['csize'] - 1
    blob = http_range(url, lo, end)
    if blob[:4] != b'PK\x03\x04':
        raise RuntimeError(f'bad local header for {entry["name"]}')
    nlen, elen = struct.unpack('<HH', blob[26:30])
    data_start = 30 + nlen + elen
    comp_data = blob[data_start:data_start + entry['csize']]
    if len(comp_data) != entry['csize']:
        raise RuntimeError(f'short payload for {entry["name"]}')
    if entry['comp'] == 0:
        raw = comp_data
    else:
        raw = zlib.decompress(comp_data, -15)
    if len(raw) != entry['usize']:
        raise RuntimeError(f'size mismatch for {entry["name"]}: {len(raw)} != {entry["usize"]}')
    if (zlib.crc32(raw) & 0xffffffff) != entry['crc']:
        raise RuntimeError(f'CRC mismatch for {entry["name"]}')
    path = dest_path(out, entry['rel'])
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, 'wb') as f:
        f.write(raw)
    return entry['rel']


def main():
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', default='api17-sysroot', help='output directory (default: api17-sysroot)')
    ap.add_argument('--url', default=URL, help='NDK r10e zip URL')
    ap.add_argument('--workers', type=int, default=16, help='parallel range requests')
    args = ap.parse_args()

    print(f'sysroot: reading ZIP directory from {args.url}')
    size = http_head_size(args.url)
    cd = read_central_directory(args.url, size)
    entries = parse_entries(cd)
    if not entries:
        sys.exit('no API-17 entries found in archive')
    if not any(e['rel'] == 'lib/libc.so' for e in entries):
        sys.exit('API-17 libc.so stub missing from archive listing')

    os.makedirs(args.out, exist_ok=True)
    done = 0
    with concurrent.futures.ThreadPoolExecutor(max_workers=args.workers) as ex:
        futures = {ex.submit(fetch_one, args.url, e, args.out): e for e in entries}
        for fut in concurrent.futures.as_completed(futures):
            fut.result()
            done += 1
            if done % 100 == 0:
                print(f'sysroot: {done}/{len(entries)} files')
    print(f'sysroot: OK: {done} files written to {args.out}')
    missing = [n for n in ('libc.so', 'libm.so', 'libdl.so', 'liblog.so')
               if not os.path.isfile(os.path.join(args.out, n))]
    if missing:
        sys.exit('missing expected stubs: ' + ', '.join(missing))
    if not os.path.isfile(os.path.join(args.out, 'include', 'stdio.h')):
        sys.exit('missing API-17 headers')
    return 0


if __name__ == '__main__':
    sys.exit(main())
