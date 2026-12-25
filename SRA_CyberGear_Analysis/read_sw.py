from pathlib import Path
import re,struct,zlib
base=Path('source/SRA')
tab=bytes(i//16+16*(i%16) for i in range(256))
def entries(p):
 x=p.read_bytes()
 for m in re.finditer(b'\x14\x00\x06\x00\x08\x00',x):
  i=m.start()
  crc,c,u,n=struct.unpack_from('<4I',x,i+10)
  k=i+26+n
  name=x[i+26:k].translate(tab).decode(errors='replace')
  if c>len(x) or n>200 or u>100000000:continue
  try:
   obj=zlib.decompress(x[k:k+c],-15)
   if len(obj)==u and zlib.crc32(obj)==crc: yield name,obj
  except zlib.error: pass
if __name__=='__main__':
 for f in base.glob('*.SLDASM'):
  for name,d in entries(f):
   if f.stem[0]=='机':print(name,len(d),d[:24])
   if 'INSTANCETREE' in name.upper():
    Path('assembly.xml' if f.stem[0]=='机' else 'motor.xml').write_bytes(d)
