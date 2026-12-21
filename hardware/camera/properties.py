# SPDX-License-Identifier: Apache-2.0
import struct
from pathlib import Path
# A process-local legacy bionic property area for the isolated ARM64 HAL.
data=bytearray(128)
def put(at,n): struct.pack_into('<I',data,at,n)
def alloc(b):
 p=len(data); data.extend(b);data.extend(bytes(-len(data)%4));return p
def add(parent,name,full,val):
 part,*rest=name.split(b'.',1)
 ref=parent+16
 while True:
  q=struct.unpack_from('<I',data,ref)[0]
  if q==0:
   q=alloc(struct.pack('<5I',len(part),0,0,0,0)+part+b'\0')
   put(ref,q);break
  s=data[q+20:q+20+struct.unpack_from('<I',data,q)[0]]
  if s==part:break
  ref=q+(8 if (len(part),part)<(len(s),s) else 12)
 if rest:add(q,rest[0],full,val)
 else:
  assert len(val)<92
  put(q+4,alloc(struct.pack('<I92s',len(val)<<24,val)+full+b'\0'))
props={'ro.board.platform':'kona','ro.hardware':'qcom','ro.product.board':'kona','ro.product.device':'timelm','ro.soc.manufacturer':'QTI','ro.hardware.egl':'adreno','ro.build.version.sdk':'36','ro.vendor.build.version.sdk':'36','ro.product.cpu.abi':'arm64-v8a','ro.arch':'arm64','ro.build.version.codename':'REL'}
for key,val in props.items():add(0,key.encode(),key.encode(),val.encode())
head=struct.pack('<4I',len(data),1,0x504f5250,0xfc6ed0ab)
Path('props.bin').write_bytes((head+bytes(112)+data).ljust(131072,b'\0'))
