#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Copy an LLVM indexed .profdata without the padding between hash-table buckets.

clang reads profiles through the bucket offset table and ignores that padding, but
llvm-profdata show/merge walk the payload in order and fail on it. Python port of the
ProfdataUnpadder step in .github/workflows/release-binaries.yml.
"""
import struct
import sys


def unpad(src: str, dst: str) -> None:
    data = open(src, 'rb').read()
    if len(data) < 88 or struct.unpack_from('<Q', data, 0)[0] != 0x8169666f72706cff:
        open(dst, 'wb').write(data)
        return
    version, = struct.unpack_from('<Q', data, 8)
    hashoff, memprof, binaryid, temporal, vtable = struct.unpack_from('<5Q', data, 32)
    pstart = 72
    sfields, sentries = struct.unpack_from('<QQ', data, pstart)
    pstart += 16 + sfields * 8 + sentries * 24
    if version & (1 << 57):
        cf, ce = struct.unpack_from('<QQ', data, pstart)
        pstart += 16 + cf * 8 + ce * 24
    nbuckets, nentries = struct.unpack_from('<QQ', data, hashoff)
    buckets = struct.unpack_from('<%dQ' % nbuckets, data, hashoff + 16)
    out = bytearray(data[:pstart])
    new_buckets = [0] * nbuckets
    for i, b in enumerate(buckets):
        if not b:
            continue
        new_buckets[i] = len(out)
        nitems, = struct.unpack_from('<H', data, b)
        cur = b + 2
        for _ in range(nitems):
            klen, dlen = struct.unpack_from('<QQ', data, cur + 8)
            cur += 24 + klen + dlen
        out += data[b:cur]
    while len(out) & 7:
        out.append(0)
    new_hash = len(out)
    delta = hashoff - new_hash
    out += struct.pack('<QQ', nbuckets, nentries)
    out += struct.pack('<%dQ' % nbuckets, *new_buckets)
    out += data[hashoff + 16 + nbuckets * 8:]
    struct.pack_into('<5Q', out, 32, new_hash,
                     memprof - delta if memprof else 0,
                     binaryid - delta if binaryid else 0,
                     temporal - delta if temporal else 0,
                     vtable - delta if vtable else 0)
    open(dst, 'wb').write(out)


if __name__ == '__main__':
    unpad(sys.argv[1], sys.argv[2])
