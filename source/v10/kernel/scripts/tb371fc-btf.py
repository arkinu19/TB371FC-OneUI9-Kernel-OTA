#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0
"""Store full pahole output in independent 16 KiB deflate blocks."""
import hashlib, pathlib, struct, sys, zlib
def pack(raw):
    magic,ver,flags,n,t,tn,s,sn=struct.unpack_from('<HBB5I',raw)
    assert magic==0xeb9f and ver==1 and n+t+tn<=n+s and n+s+sn==len(raw)<2**31
    assert all(x in raw[n+s:] for x in (b'task_struct\0',b'dma_buf\0',b'sock\0',b'wakeup_source\0'))
    size=16384
    offsets=[4*(2+(len(raw)+size-1)//size)]
    parts=[]
    for i in range(0,len(raw),size):
        page=raw[i:i+size]
        stream=zlib.compressobj(5,zlib.DEFLATED,-15)
        part=stream.compress(page)+stream.flush()
        assert zlib.decompress(part,-15)==page
        parts.append(part)
        offsets.append(offsets[-1]+len(part))
    return struct.pack('<%dI'%(1+len(offsets)),len(raw),*offsets)+b''.join(parts)
if __name__=='__main__':
    raw=pathlib.Path(sys.argv[1]).read_bytes()
    blob=pack(raw)
    pathlib.Path(sys.argv[2]).write_bytes(blob)
    print('BTF',len(raw),len(blob),hashlib.sha256(raw).hexdigest())
