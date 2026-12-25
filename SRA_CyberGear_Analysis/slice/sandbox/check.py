from estimate import *
def demo():
 p=tmp/'cube.stl'
 corners=[(20*(i&1),20*((i>>1)&1),20*((i>>2)&1)) for i in range(8)]
 data=bytearray(b' '*80+struct.pack('<I',12))
 for x,y,z,w in [(0,2,3,1),(4,5,7,6),(0,1,5,4),(1,3,7,5),(2,6,7,3),(0,4,6,2)]:
    for s,t,u in [(x,y,z),(x,z,w)]:
        data.extend(struct.pack('<12fH',0,0,0,*corners[s],*corners[t],*corners[u],0))
 p.write_bytes(data)
 return p
configs()
run(demo(),tmp/'test')
