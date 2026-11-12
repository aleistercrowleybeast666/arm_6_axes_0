"""Small, non-executing NRBF inspector for trusted editor-created DGUS samples.

Does not deserialize .NET objects or load vendor executable code. Supports the
ordinary BinaryFormatter records used by DGUS; preserves record/member order.
"""
from __future__ import annotations
import argparse
import json
import math
import struct
import copy
from pathlib import Path


class Reader:
    def __init__(self, data: bytes):
        self.data, self.pos = data, 0
        self.objects, self.metadata, self.libraries = {}, {}, {}
        self.records = []

    def raw(self, n):
        b = self.data[self.pos:self.pos+n]
        if len(b) != n:
            raise EOFError((self.pos, n))
        self.pos += n
        return b

    def u8(self): return self.raw(1)[0]
    def i32(self): return struct.unpack('<i', self.raw(4))[0]

    def string(self):
        n = shift = 0
        while True:
            b = self.u8()
            n |= (b & 127) << shift
            if b < 128: break
            shift += 7
            if shift > 28: raise ValueError('bad string length')
        return self.raw(n).decode('utf-8')

    def primitive(self, kind):
        formats = {1:'?',2:'B',3:'H',6:'d',7:'h',8:'i',9:'q',10:'b',11:'f',12:'q',13:'q',14:'H',15:'I',16:'Q'}
        if kind == 5: return self.string()
        if kind == 17: return None
        if kind == 18: return self.string()
        if kind not in formats: raise ValueError(('primitive', kind, self.pos))
        f = formats[kind]
        return struct.unpack('<'+f, self.raw(struct.calcsize(f)))[0]

    def info(self, kind):
        if kind in (0,7): return self.u8()
        if kind == 3: return self.string()
        if kind == 4: return [self.string(), self.i32()]
        if kind in (1,2,5,6): return None
        raise ValueError(('binary type', kind))

    def values(self, types, infos):
        return [self.primitive(inf) if typ == 0 else self.record() for typ,inf in zip(types,infos)]

    def array_values(self, count, typ, inf):
        values = []
        while len(values) < count:
            v = self.primitive(inf) if typ == 0 else self.record()
            if isinstance(v, dict) and v['record'] in (13,14):
                values.extend([None]*v['count'])
            else: values.append(v)
        if len(values) != count: raise ValueError('array null overflow')
        return values

    def record(self):
        off = self.pos
        tag = self.u8()
        r = {'record':tag, 'offset':off}
        if tag == 0:
            r.update(root=self.i32(), header=self.i32(), major=self.i32(), minor=self.i32())
        elif tag == 12:
            r.update(id=self.i32(), name=self.string())
            self.libraries[r['id']] = r['name']
        elif tag in (4,5):
            r.update(id=self.i32(), name=self.string())
            count = self.i32()
            r['names'] = [self.string() for _ in range(count)]
            r['types'] = [self.u8() for _ in range(count)]
            r['infos'] = [self.info(t) for t in r['types']]
            if tag == 5: r['library'] = self.i32()
            self.metadata[r['id']] = r
            self.objects[r['id']] = r
            r['values'] = self.values(r['types'], r['infos'])
        elif tag == 1:
            r.update(id=self.i32(), metadata=self.i32())
            self.objects[r['id']] = r
            meta = self.metadata[r['metadata']]
            r['values'] = self.values(meta['types'], meta['infos'])
        elif tag == 6:
            r.update(id=self.i32(), value=self.string())
            self.objects[r['id']] = r
        elif tag == 7:
            r.update(id=self.i32(), array_type=self.u8())
            rank = self.i32()
            r['lengths'] = [self.i32() for _ in range(rank)]
            if r['array_type'] in (3,4,5): r['lower_bounds'] = [self.i32() for _ in range(rank)]
            r['type'] = self.u8()
            r['info'] = self.info(r['type'])
            self.objects[r['id']] = r
            r['values'] = self.array_values(math.prod(r['lengths']),r['type'],r['info'])
        elif tag == 8:
            r['type'] = self.u8()
            r['value'] = self.primitive(r['type'])
        elif tag == 9: r['ref'] = self.i32()
        elif tag in (10,11): pass
        elif tag in (13,14): r['count'] = self.u8() if tag == 13 else self.i32()
        elif tag == 15:
            r.update(id=self.i32(), length=self.i32(), type=self.u8())
            self.objects[r['id']] = r
            r['values'] = [self.primitive(r['type']) for _ in range(r['length'])]
        elif tag in (16,17):
            r.update(id=self.i32(), length=self.i32())
            self.objects[r['id']] = r
            r['values'] = self.array_values(r['length'],2,None)
        else: raise ValueError(('unsupported record', tag, off))
        r['end'] = self.pos
        return r

    def parse(self):
        while self.pos < len(self.data):
            r = self.record()
            self.records.append(r)
            if r['record'] == 11: break
        if self.pos != len(self.data): raise ValueError(('trailing data', len(self.data)-self.pos))
        return self

    def resolve(self, value):
        if isinstance(value,dict) and value['record'] == 9:
            return self.objects[value['ref']]
        return value

    def summary(self):
        out = []
        for ident,r in self.objects.items():
            if r['record'] in (1,4,5):
                m = self.metadata[r['metadata']] if r['record'] == 1 else r
                def short(v):
                    v = self.resolve(v)
                    if v is None: return None
                    if not isinstance(v,dict): return v
                    if v['record'] == 6: return v['value']
                    if v['record'] == 10: return None
                    return {'id':v.get('id'), 'record':v['record']}
                out.append({'id':ident,'class':m['name'],'fields':{k:short(v) for k,v in zip(m['names'],r['values'])}})
        return out

    def fields(self, r):
        m = self.metadata[r['metadata']] if r['record'] == 1 else r
        return dict(zip(m['names'], r['values']))

    def set_field(self, r, name, value):
        m = self.metadata[r['metadata']] if r['record'] == 1 else r
        r['values'][m['names'].index(name)] = value


class Writer:
    def __init__(self, parsed: Reader):
        self.parsed, self.output = parsed, bytearray()

    def raw(self, b): self.output.extend(b)
    def u8(self, n): self.raw(bytes([n]))
    def i32(self, n): self.raw(struct.pack('<i', n))

    def string(self, text):
        b = text.encode('utf-8')
        n = len(b)
        while n >= 128:
            self.u8((n & 127) | 128)
            n >>= 7
        self.u8(n)
        self.raw(b)

    def primitive(self, kind, value):
        formats={1:'?',2:'B',3:'H',6:'d',7:'h',8:'i',9:'q',10:'b',11:'f',12:'q',13:'q',14:'H',15:'I',16:'Q'}
        if kind in (5,18): self.string(value)
        elif kind == 17: pass
        else: self.raw(struct.pack('<'+formats[kind],value))

    def info(self, kind, value):
        if kind in (0,7): self.u8(value)
        elif kind == 3: self.string(value)
        elif kind == 4:
            self.string(value[0]); self.i32(value[1])

    def values(self, types, infos, values):
        for typ,inf,v in zip(types,infos,values):
            if typ == 0: self.primitive(inf,v)
            else: self.record(v)

    def record(self,r):
        if r is None:
            self.u8(10)
            return
        tag=r['record']; self.u8(tag)
        if tag == 0:
            for k in ('root','header','major','minor'): self.i32(r[k])
        elif tag == 12:
            self.i32(r['id']); self.string(r['name'])
        elif tag in (4,5):
            self.i32(r['id']); self.string(r['name']); self.i32(len(r['names']))
            for name in r['names']: self.string(name)
            for typ in r['types']: self.u8(typ)
            for typ,inf in zip(r['types'],r['infos']): self.info(typ,inf)
            if tag == 5: self.i32(r['library'])
            self.values(r['types'],r['infos'],r['values'])
        elif tag == 1:
            self.i32(r['id']); self.i32(r['metadata'])
            m=self.parsed.metadata[r['metadata']]
            self.values(m['types'],m['infos'],r['values'])
        elif tag == 6:
            self.i32(r['id']); self.string(r['value'])
        elif tag == 7:
            self.i32(r['id']); self.u8(r['array_type']); self.i32(len(r['lengths']))
            for n in r['lengths']: self.i32(n)
            for n in r.get('lower_bounds',[]): self.i32(n)
            self.u8(r['type']); self.info(r['type'],r['info'])
            self.values([r['type']]*len(r['values']),[r['info']]*len(r['values']),r['values'])
        elif tag == 8:
            self.u8(r['type']); self.primitive(r['type'],r['value'])
        elif tag == 9: self.i32(r['ref'])
        elif tag in (10,11): pass
        elif tag == 13: self.u8(r['count'])
        elif tag == 14: self.i32(r['count'])
        elif tag == 15:
            self.i32(r['id']); self.i32(len(r['values'])); self.u8(r['type'])
            for v in r['values']: self.primitive(r['type'],v)
        elif tag in (16,17):
            self.i32(r['id']); self.i32(len(r['values']))
            for v in r['values']: self.record(v)
        else: raise ValueError(('unsupported write record',tag))

    def write(self):
        for r in self.parsed.records: self.record(r)
        return bytes(self.output)


class Cloner:
    """Copy a control graph, retain original class metadata, allocate fresh IDs.

    Original template records are retained as unreachable trusted seed objects.
    This means shared strings/class metadata continue to exist and are emitted
    before generated controls. No constructor or .NET deserializer is executed.
    """
    def __init__(self, parsed):
        self.p=parsed
        # NRBF's negative IDs denote inline/value objects; the .NET reader
        # normalizes their absolute value for registration. Positive and
        # negative allocations MUST therefore share one unique magnitude.
        self.next_id=max([abs(i) for i in parsed.objects]+[0])+1

    def allocate(self, old=1):
        v=self.next_id
        self.next_id+=1
        return -v if old<0 else v

    def control(self, source):
        mapping, copies, extras = {}, {}, []
        def reserve(ident):
            if ident not in mapping: mapping[ident]=self.allocate(ident)
            return mapping[ident]
        def rec(r, via_ref=False):
            if r is None or not isinstance(r,dict): return copy.deepcopy(r)
            tag=r['record']
            if tag == 9:
                ident=r['ref']; reserve(ident)
                if ident not in copies:
                    # Placeholder prevents a malformed cyclic graph looping forever.
                    copies[ident]=None
                    obj=rec(self.p.objects[ident])
                    copies[ident]=obj; extras.append(obj)
                return {'record':9,'ref':mapping[ident]}
            out=copy.deepcopy(r)
            if 'id' in r:
                ident=r['id']; out['id']=reserve(ident)
                copies[ident]=out
            if 'values' in r: out['values']=[rec(v) for v in r['values']]
            # ClassWithId metadata references deliberately retain the already
            # emitted original template metadata ID, not a copied definition.
            return out
        root=rec(source)
        def register(r):
            if not isinstance(r,dict): return
            if 'id' in r:
                self.p.objects[r['id']]=r
                if r['record'] in (4,5): self.p.metadata[r['id']]=r
            for v in r.get('values',[]): register(v)
        register(root)
        for r in extras: register(r)
        return root,extras

    def string(self,text):
        return {'record':6,'id':self.allocate(),'value':text}


if __name__ == '__main__':
    ap = argparse.ArgumentParser()
    ap.add_argument('input',type=Path)
    ap.add_argument('--out',type=Path)
    ap.add_argument('--full',action='store_true')
    args=ap.parse_args()
    p=Reader(args.input.read_bytes()).parse()
    obj={'libraries':p.libraries,'objects':p.summary()}
    if args.full: obj['records']=p.records
    text=json.dumps(obj,ensure_ascii=True,indent=2)
    if args.out: args.out.write_text(text,encoding='utf-8')
    else: print(text)
