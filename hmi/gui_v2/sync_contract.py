from pathlib import Path
import csv,json,re,importlib.util
P=Path(__file__).resolve().parent;R=P.parents[1]
def enum(name):
    text=(R/'UI/hmi_dgus.h').read_text(encoding='utf-8')
    match=re.search(r'typedef enum\s*\{([^{}]+)\}\s*'+name+r';',text,re.S)
    assert match,name
    value=-1;result={}
    for item in match[1].split(','):
        item=item.strip()
        if not item:continue
        if '=' in item:key,raw=map(str.strip,item.split('='));value=int(raw,0)
        else:key=item;value+=1
        result[key]=value
    return result
events=enum('HmiGuiAction');keys=enum('HmiKey')
events.update({k:v for k,v in keys.items() if k in ('HMI_KEY_NONE','HMI_KEY_BACK','HMI_KEY_SOFT_STOP','HMI_KEY_RECORD_FINISH')})
def write(name,rows):
    with (P/name).open('w',encoding='utf-8-sig',newline='') as f:
        w=csv.DictWriter(f,fieldnames=rows[0]);w.writeheader();w.writerows(rows)
bits={0x10:0,0x11:1,0x20:2,0x21:2,0x22:2,0x23:2,0x30:3,0x31:4,0x32:5,
      0x40:6,0x41:7,0x42:8,0x50:9,0x51:10,0x52:11,0x60:12,0x61:13,0x62:14,6:15,4:16}
write('event_map.csv',[dict(code=f'0x{v:04X}',symbol=k,vp='0x5020',words=2,control_bit=bits.get(v,''),
    note='independent stop' if v==5 else 'no touch rearm' if v in (0x7e,0x7f) else 'matching committed token plus physical release required') for k,v in sorted(events.items(),key=lambda x:x[1])])
status_names=['protocol_version','context_token','main_page','mode','controls_low','controls_high','selected_action',
 'selected_file_index','first_file_index','custom_count','file_page_number','file_page_count','progress_percent',
 'recorded_samples','elapsed_seconds','startup','robot','operation','command_result','operation_result','track_result',
 'storage_result','flags','online_motors','catalog_revision_low','catalog_revision_high','command_revision_low',
 'command_revision_high','request_result','session_connected','crc_enabled','file_rows']
texts=['chosen-name','message','control','motors','pressure','storage','file-0','file-1','file-2','delete-name','output-state','chosen-short','chosen-continuation']
rows=[dict(vp='0x5020',words=2,direction='screen_to_mcu',name='context_token,action',encoding='two uint16 BE; single 0x83 upload')]
rows += [dict(vp=f'0x{0x5500+i:04X}',words=1,direction='mcu_to_screen',name=name,encoding='TrackResult: file outcome when active, otherwise track outcome' if i==20 else 'uint16 BE') for i,name in enumerate(status_names)]
rows += [dict(vp=f'0x{0x5300+i*32:04X}',words=32,direction='mcu_to_screen',name=name,encoding='UTF-16BE BMP; FFFF padding') for i,name in enumerate(texts)]
write('vp_map.csv',rows)
spec=importlib.util.spec_from_file_location('screen_bridge_model',P/'screen_bridge_model.py');mod=importlib.util.module_from_spec(spec);spec.loader.exec_module(mod)
write('event_frames.csv',[dict(symbol=k,token='0x1234 fixture only',crc=crc,hex=mod.upload(0x1234,v,crc).hex(' ').upper()) for k,v in sorted(events.items(),key=lambda x:x[1]) for crc in (False,True)])
(P/'qa/screen_bridge.json').write_text(json.dumps(mod.self_test(),indent=2),encoding='utf-8')
design=json.loads((P/'design.json').read_text(encoding='utf-8'))
bindings=[]
for view in design['views']:
    for e in view['elements']:
        source=e.get('source')
        if source:
            vp=f'0x{0x5300+texts.index(source)*32:04X}' if source in texts else 'derived: 550A/550B' if source=='file-page' else 'derived: 5509==0' if source=='file-empty' else 'derived: 551D plus screen RX watchdog' if source=='link-state' else '0x550D' if source=='samples' else '0x550C'
            bindings.append(dict(view=view['key'],source=source,vp=vp,x=e['x'],y=e['y'],width=e['w'],height=e['h'],visible_when='operation==OP_EXECUTING or operation==OP_WAIT_FORCE' if source=='progress' else 'always'))
write('widget_bindings.csv',bindings)
touch=list(csv.DictReader((P/'touch_map.csv').open(encoding='utf-8-sig')))
for row in touch:
    value=int(row['existing_key']) if row['existing_key'] else None
    assert value in events.values() or value is None,row
    row['event_vp']='0x5020';row['control_bit']=bits.get(value,'always' if value==5 else '')
    row['exclude_from_native']=row['view']=='files-populated' or row['action']==''
    row['picture_template']={'operations':0,'files':1,'start-confirm':2,'delete-confirm':3,'running':4,'recording':5,'result':6,'files-populated':7}[row['view']]
write('touch_map.csv',touch)
(P/'page_map.json').write_text(json.dumps({'main_pages':{'operations':0,'files':1},'hardware_picture_templates':{
 'normal_operations':0,'normal_files':1,'start_confirm':2,'delete_confirm':3,'running':4,'recording':5,'result':6},
 'files_populated_preview_only':7,'status_commit_vp':'0x5500','native_project_validated':False},indent=2),encoding='utf-8')
print('Exported contract:',len(events),'events,',len(status_names),'status words,',len(texts),'text fields;',len(touch),'touch controls')
