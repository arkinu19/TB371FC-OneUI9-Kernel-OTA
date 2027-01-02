#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-2.0-only
"""Derive a single verifier target from this exact vmlinux BTF at link time."""
import ctypes as c,struct,sys,pathlib
lib=c.CDLL('libbpf.so.1')
lib.btf__parse.restype=c.c_void_p
lib.btf__type_by_id.restype=c.POINTER(c.c_uint32)
lib.btf__name_by_offset.restype=c.c_char_p
def check(x):
 if not x: raise RuntimeError('incompatible DMA iterator ABI')
def inspect(path,name):
 b=c.c_void_p(lib.btf__parse(bytes(path),None))
 check(b.value and b.value<2**63)
 def ty(i):
  p=lib.btf__type_by_id(b,i)
  check(p)
  return p
 def kind(p):return (p[1]>>24)&31
 def label(off):return lib.btf__name_by_offset(b,off).decode()
 def strip(i):
  for _ in range(32):
   p=ty(i)
   if kind(p) not in (8,9,10,11,18):return p
   i=p[2]
  raise RuntimeError('modifiers')
 def ptr(i,nm):
  p=strip(i)
  check(kind(p)==2)
  v=strip(p[2])
  check(kind(v)==4 and label(v[0])==nm and v[2]>0)
  return v
 def matches(p,nm):
  x=[(p[j+1],p[j+2]) for j in range(3,3+3*(p[1]&65535),3) if label(p[j])==nm]
  for j in range(3,3+3*(p[1]&65535),3):
   if p[j]:continue
   inner=strip(p[j+1])
   if kind(inner) in (4,5):
    x.extend((k,a+p[j+2]) for k,a in matches(inner,nm))
  return x
 def field(p,nm):
  x=matches(p,nm)
  if len(x)!=1:print('missing',nm,label(p[0]),x)
  check(len(x)==1 and x[0][1]%8==0)
  return x[0]
 try:
  idx=lib.btf__find_by_name_kind(b,name.encode(),12)
  check(0<idx<2**24)
  f=ty(idx);p=ty(f[2])
  check(kind(f)==12 and kind(p)==13 and (p[1]&65535)==2)
  check(kind(strip(p[2]))==1 and strip(p[2])[2]==4)
  m=ptr(p[4],'bpf_iter_meta')
  check(field(m,'seq')[1]==0 and m[2]==24)
  ptr(field(m,'seq')[0],'seq_file')
  if name=='bpf_iter_dmabuf':
   v=ptr(p[6],'dma_buf')
   ino=ptr(field(ptr(field(v,'file')[0],'file'),'f_inode')[0],'inode')
   for t,k in [(v,'size'),(v,'name'),(v,'exp_name'),(ino,'i_ino')]:
    u=strip(field(t,k)[0])
    check(kind(u)==2 if 'name' in k else kind(u)==1 and u[2]==8)
  print('Verified BTF',name,idx,flush=True)
  return idx
 finally:lib.btf__free(b)
if __name__=='__main__':
 path=pathlib.Path(sys.argv[1])
 if len(sys.argv)==2:
  inspect(path,'bpf_iter_bpf_map')
 else:
  out=pathlib.Path(sys.argv[2])
  out.write_bytes(struct.pack('<I',inspect(path,'bpf_iter_dmabuf')))
