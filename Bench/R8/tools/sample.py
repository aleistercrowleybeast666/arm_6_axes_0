"""Create a low-amplitude A6TR transfer sample. Does not send a START."""
import math,struct,zlib
from identity import ROOT
count=128
payload=b''.join(struct.pack('<6h',round(25*(1-math.cos(2*math.pi*i/(count-1)))),5200,-14200,0,9000,0)
                 for i in range(count))
prefix=struct.pack('<4sHHBBH6I',b'A6TR',1,40,6,1,0,40000,count,0x6683cdeb,len(payload),zlib.crc32(payload),0)
(ROOT/'build/sample.a6tr').write_bytes(prefix+struct.pack('<I',zlib.crc32(prefix))+payload)
