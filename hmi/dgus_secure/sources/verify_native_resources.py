"""Independently inspect DGUS source and actual compiler output; never creates bins."""
from __future__ import annotations
import argparse
from collections import Counter,defaultdict
import csv
import hashlib
import json
from pathlib import Path
import struct
from nrbf import Reader


def require(test,message):
    if not test: raise AssertionError(message)


def fields(p,r): return p.fields(r)


def source_controls(project):
    result=[]
    for file in sorted((project/'TFT').glob('*.tft')):
        p=Reader(file.read_bytes()).parse()
        root=p.objects[p.records[0]['root']]
        page=fields(p,root)['ImageIndex']
        graphics=p.resolve(fields(p,root)['Items'])
        gf=fields(p,graphics)
        items=p.resolve(gf['List`1+_items'])['values'][:gf['List`1+_size']]
        for item in items:
            r=p.resolve(item); rf=fields(p,r)
            cfg=p.resolve(rf['ConfigVar']); cf=fields(p,cfg)
            m=p.metadata[cfg['metadata']] if cfg['record']==1 else cfg
            def val(v):
                v=p.resolve(v)
                if isinstance(v,dict) and v['record']==6:return v['value']
                return v
            rect=fields(p,p.resolve(rf['Rectangle']))
            bounds=[rect[k] for k in ('x','y','width','height')]
            require(0<=bounds[0]<800 and 0<=bounds[1]<480 and bounds[2]>0 and bounds[3]>0 and
                    bounds[0]+bounds[2]<=800 and bounds[1]+bounds[3]<=480,f'bad native bounds {file}:{bounds}')
            entry={'page':page,'class':m['name'],'bounds':bounds,'fields':{k:val(v) for k,v in cf.items()}}
            result.append(entry)
    return result


def verify_sources(project,gui_root,manifest):
    src=source_controls(project)
    with (gui_root/'touch_map.csv').open(encoding='utf-8-sig',newline='') as f:
        expected=[r for r in csv.DictReader(f) if r['exclude_from_native']=='False']
    all_touches=[r for r in src if r['class'].endswith('.Key_DO_Ret')]
    actual=[r for r in all_touches if not str(r['fields']['VarName']).startswith('page-proof-')]
    helpers=[r for r in all_touches if str(r['fields']['VarName']).startswith('page-proof-')]
    require(len(actual)==len(expected)==37,'source touch count must match 37 approved CSV rows')
    require(len(helpers)==7 and len(all_touches)==44,'exactly 7 page helpers and37 normal controls required')
    require(Counter(r['page'] for r in helpers)==Counter(range(7)),'one page helper per page required')
    for r in helpers:
        f=r['fields']
        require(f['VarName']==f"page-proof-{r['page']}",'helper ID/page mismatch')
        require(r['bounds']==[0,0,2,2],'helper editable area must be2x2 at top corner')
        for key,v in {'Pic_Id':r['page'],'Pic_Next':-1,'Pic_On':-1,'tp_code':0xFE08,
                      'Keying':True,'KeyCode':0xE0,'TP_ON':1,'TP_ON_C':0,'TP_OFF':0,
                      'VP1S':0x14,'VP1T':0x574A,'LEN1':4,'LEN2':0,'LEN3':0}.items():
            require(f[key]==v,f'helper {key} mismatch')
    require(Counter(r['fields']['VarName'] for r in actual)==Counter(r['id'] for r in expected),'native/CSV ID mismatch')
    byname={r['fields']['VarName']:r for r in actual}
    pages={p['name']:p['page'] for p in manifest['pages']}
    for e in expected:
        r=byname[e['id']]; f=r['fields']; action=int(e['existing_key'])
        off=0x60A0 if action==5 else 0x6000+action*0x20
        on=off if action==5 else off+0x10
        require(r['page']==pages[e['view']],f"wrong page {e['id']}")
        require(r['bounds']==[int(e[k]) for k in ('x','y','width','height')],f"wrong geometry {e['id']}")
        for key,v in {'Pic_Id':r['page'],'Pic_Next':-1,'Pic_On':-1,'tp_code':0xFE08,
                      'TP_ON':1,'TP_ON_C':0,'TP_OFF':1,'VP1S':on,'VP1T':0x5600,'LEN1':24,
                      'VP3S':off,'VP3T':0x5600,'LEN3':24}.items():
            require(f[key]==v,f"{e['id']} {key}: expected {v}, actual {f[key]}")
    text=[r for r in src if r['class'].endswith('.TextShow')]
    nums=[r for r in src if r['class'].endswith('.DataTextShow')]
    for r in text:
        f=r['fields']
        for k,v in {'Font1_Id':23,'FontX_Dot':16,'FontY_Dot':16,'Text_Length':64,'Encode_Mode':5}.items():
            require(f[k]==v,f'text field {k}: {f[k]} != {v}')
        require(0x700A<=f['Var_Point']<=0x724A and (f['Var_Point']-0x700A)%0x30==0,'wrong production text VP')
    require(len(text)==26 and len(nums)==11,'expected native display counts 26/11')
    filename_capacity=[]
    for r in text:
        name=r['fields']['Var_Name'];x,y,w,h=r['bounds']
        count=31 if name.endswith(('chosen-name','delete-name')) or name.startswith('files-file-') else 0
        if name.endswith('chosen-short'):count=16
        elif name.endswith('chosen-continuation'):count=15
        if count:
            cols=w//16; rows=h//16
            require(cols*rows>=count,f'full-width Unicode filename may clip in {name}')
            filename_capacity.append({'name':name,'max_cells':cols*rows,'required_cells':count})
        if name.startswith('files-file-'):
            row=int(name[-1]); top=246+46*row
            require(top<=y and y+h<=top+44,'file text must stay inside existing touch target')
        if name in ('running-message','recording-message','result-message'):
            next_label={'running-message':260,'recording-message':230,'result-message':274}[name]
            require(y+h<next_label,'message text overlaps next static label')
    return {'touches':len(actual),'page_helpers':len(helpers),'total_touches':len(all_touches),
            'unicode_texts':len(text),'numeric_fields':len(nums),'source_files':7,
            'filename_geometry':filename_capacity}


def word(data,offset): return struct.unpack_from('>H',data,offset)[0]


def bin_file(project,prefix):
    fs=[p for p in (project/'DWIN_SET').iterdir() if p.is_file() and p.suffix.lower()=='.bin' and p.name.startswith(prefix)]
    require(len(fs)==1,f'exactly one actual {prefix}*.bin required, got {[p.name for p in fs]}')
    return fs[0]


def expected_from_manifest(manifest,kind):
    return [(p['page'],c) for p in manifest['pages'] for c in p['controls'] if c['kind']==kind]


def verify_compiled13(file,gui_root,manifest):
    data=file.read_bytes()
    expected=[]
    with (gui_root/'touch_map.csv').open(encoding='utf-8-sig',newline='') as f:
        rows=[r for r in csv.DictReader(f) if r['exclude_from_native']=='False']
    pages={p['name']:p['page'] for p in manifest['pages']}
    for e in rows:
        action=int(e['existing_key']);off=0x60A0 if action==5 else 0x6000+action*0x20
        on=off if action==5 else off+0x10
        expected.append((pages[e['view']],int(e['x']),int(e['y']),int(e['x'])+int(e['width']),
                         int(e['y'])+int(e['height']),on,off))
    actual=[]; helpers=[]; details=[]; ordinals=defaultdict(int)
    # All approved controls are fixed 48-byte FE08 records. Any nonblank
    # unexpected record or trailing data is an error, not silently skipped.
    for offset in range(0,len(data),48):
        r=data[offset:offset+48]
        if all(x in (0,255) for x in r): continue
        require(len(r)==48,f'13 truncated record at {offset}')
        require(r[14:16]==bytes.fromhex('FE08'),f'13 non-FE08 touch at {offset}: {r[14:16].hex()}')
        page=word(r,0)&0x0FFF
        require(word(r,10)>=0xFF00 and word(r,12)>=0xFF00,'touch must not self navigate')
        require(r[16]==r[24]==r[32]==0xFE,'FE08 event prefix mismatch')
        coords=tuple(word(r,n) for n in (2,4,6,8))
        ordinals[page]+=1
        if word(r,18)==0x0014 and word(r,20)==0x574A:
            require((r[17],r[25],r[33])==(1,0,0),'helper press/hold/release modes mismatch')
            require((r[23],r[31],r[39])==(4,0,0),'helper event lengths mismatch')
            # Real V7.651 output of Keying=true/KeyCode=E0 encodes a virtual
            # region [FFDF,0,FFE0,page+1]; D4's documented FFE0,1 lies in it.
            require(coords==(0xFFDF,0,0xFFE0,page+1),f'helper keying E0 wire region mismatch: {coords}')
            require(word(r,26)==word(r,34)==0 and word(r,28)==word(r,36)==0x574A,
                    'helper inactive event source/target fields mismatch')
            require(ordinals[page]==1,'helper must have actual touchID1')
            helpers.append({'page':page,'touch_id':ordinals[page],'source':'0014','target':'574A','length_bytes':4,'key_region':coords,'offset':offset})
            continue
        require((r[17],r[25],r[33])==(1,0,1),'FE08 press/hold/release modes mismatch')
        require(r[23]==r[39]==24,'FE08 event length must be 24 bytes')
        require(word(r,20)==word(r,36)==0x5600,'FE08 event target must be VP5600')
        require(0<=coords[0]<coords[2]<=800 and 0<=coords[1]<coords[3]<=480,'13 invalid touch area')
        actual.append((page,*coords,word(r,18),word(r,34)))
        details.append({'page':page,'touch_id':ordinals[page],'bounds':coords,'source_on':f'{word(r,18):04X}',
                        'source_off':f'{word(r,34):04X}','offset':offset})
    require(Counter(actual)==Counter(expected),'compiled13 exact geometry/source/page set differs from approved CSV')
    require(Counter(d['page'] for d in helpers)==Counter(range(7)),'compiled13 must contain exactly one helper per page')
    for page in range(7):
        require(sum(x[0]==page and x[-2:]==(0x60A0,0x60A0) for x in actual)==1,f'STOP missing/duplicated page {page}')
    for p in manifest['pages']:
        for c in p['controls']:
            if c['kind']!='touch':continue
            candidates=[d for d in details if d['page']==p['page'] and d['source_on']==c['source_on'] and d['source_off']==c['source_off']]
            require(len(candidates)==1 and candidates[0]['touch_id']==c['touch_ordinal'],f"compiled touchID mismatch for {c['id']}")
    return {'file':str(file),'bytes':len(data),'sha256':hashlib.sha256(data).hexdigest(),
            'count':len(actual),'page_helpers':helpers,'total_count':len(actual)+len(helpers),'page_counts':dict(ordinals),'touch_ids':details}


def verify_compiled14(file,manifest):
    data=file.read_bytes();texts=[];nums=[]
    require(len(data)%32==0,'14 length is not a multiple of 32')
    # Actual V7.651 output has a 16KiB page index, not the old guide's
    # fixed 2KiB/page layout. Every index entry is [count8, offset24be].
    require(data[:8]==bytes.fromhex('14444755535F3210'),'unknown 14 header/version')
    require(word(data,8)==6,'14 maximum page must be6')
    records=[]; previous_end=0x4000; page_counts={}
    for page in range(7):
        ent=data[0x10+4*page:0x14+4*page]
        count=ent[0]; start=int.from_bytes(ent[1:4],'big')
        require(count<=64,f'14 page{page} exceeds64 displays')
        require(start==previous_end,f'14 page{page} pointer is noncontiguous/overlapping')
        end=start+32*count
        require(0x4000<=start<=end<=len(data),'14 descriptor pointer out of bounds')
        records.extend((page,offset,data[offset:offset+32]) for offset in range(start,end,32))
        previous_end=end;page_counts[page]=count
    require(data[previous_end:] and all(x==255 for x in data[previous_end:]),'14 missing/invalid final FF sentinel')
    for page,offset,r in records:
        require(r[0]==0x5A and r[1] in (0x10,0x11),f'14 unexpected control at {offset}: {r[:8].hex()}')
        vp=word(r,6);x=word(r,8);y=word(r,10)
        require(word(r,2)==0xFFFF,'14 SP must be disabled to avoid runtime VP collision')
        if r[1]==0x11:
            require(word(r,22)==64,'text length must be64bytes')
            require(r[25]==23 and r[26:28]==bytes([16,16]),'text Font1/size mismatch')
            require(r[28]&15==5,'text encoding must be Unicode5')
            require(r[29]==r[30]==0,'text spacing would invalidate geometry capacity')
            b=tuple(word(r,n) for n in (14,16,18,20))
            require(0<=b[0]<b[2]<=800 and 0<=b[1]<b[3]<=480,'14 text bounds invalid')
            texts.append((page,vp,x,y,*b))
        else:
            require(r[14]==0 and r[15]==16,'numeric font must be built-in0 16dot')
            require(r[18]==0 and r[19]==5,'numeric format must unsigned16 integer')
            nums.append((page,vp,x,y))
    et=[(p,int(c['vp'],16),c['bounds'][0],c['bounds'][1],c['bounds'][0],c['bounds'][1],
         c['bounds'][0]+c['bounds'][2],c['bounds'][1]+c['bounds'][3])
        for p,c in expected_from_manifest(manifest,'unicode_text')]
    en=[(p,int(c['vp'],16),*c['bounds'][:2]) for p,c in expected_from_manifest(manifest,'uint16_number')]
    require(Counter(texts)==Counter(et),'compiled14 Unicode VP/position/textbox/page set mismatch')
    require(Counter(nums)==Counter(en),'compiled14 numeric VP/position/page set mismatch')
    return {'file':str(file),'bytes':len(data),'sha256':hashlib.sha256(data).hexdigest(),'unicode_texts':len(texts),'numeric_fields':len(nums),'page_counts':page_counts}


def verify_compiled22(file,manifest):
    data=file.read_bytes()
    require(len(data)>=0x20000,'22.bin must include full VP initialisation range')
    sources=set()
    for p in manifest['pages']:
        for c in p['controls']:
            if c['kind']=='touch': sources.update((int(c['source_on'],16),int(c['source_off'],16)))
    for vp in sources:
        require(data[vp*2:vp*2+24]==bytes(24),f'22.bin initial action source {vp:04X} must not contain active session/permit')
    for row in range(13):
        vp=0x7000+row*0x30
        require(data[vp*2:vp*2+20]==bytes(20),'22.bin must not precommit text session/permit marker')
    require(data[0x7500*2:0x7500*2+20]==bytes(20),'22.bin must not precommit status marker')
    return {'file':str(file),'bytes':len(data),'sha256':hashlib.sha256(data).hexdigest(),
            'invalid_action_sources':len(sources),'stop_initialised':False,'note':'MCU must populate software STOP source after startup'}


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--project',type=Path,required=True)
    ap.add_argument('--gui-root',type=Path,required=True)
    ap.add_argument('--compiled',action='store_true')
    ap.add_argument('--out',type=Path)
    ap.add_argument('--quiet',action='store_true')
    args=ap.parse_args()
    manifest=json.loads((args.project/'NATIVE_SOURCE_MANIFEST.json').read_text(encoding='utf-8'))
    report={'source':verify_sources(args.project,args.gui_root,manifest),'compiled_requested':args.compiled}
    if args.compiled:
        report['13']=verify_compiled13(bin_file(args.project,'13'),args.gui_root,manifest)
        report['14']=verify_compiled14(bin_file(args.project,'14'),manifest)
        report['22']=verify_compiled22(bin_file(args.project,'22'),manifest)
    report['result']='PASS'
    text=json.dumps(report,ensure_ascii=False,indent=2)
    if args.out: args.out.write_text(text,encoding='utf-8')
    if args.quiet:
        print(json.dumps({'result':report['result'],'source':report['source'],'compiled':args.compiled,
                          'hashes':{k:report[k]['sha256'] for k in ('13','14','22') if k in report}},ensure_ascii=True))
    else: print(text)


if __name__=='__main__': main()
