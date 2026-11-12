from pathlib import Path
import csv,json,re
P=Path(__file__).resolve().parent
def c_enum(text,name):
    text=re.sub(r'/\*.*?\*/|//[^\n]*','',text,flags=re.S)
    match=re.search(r'typedef\s+enum\s*\{([^{}]*)\}\s*'+re.escape(name)+r'\s*;',text,re.S)
    assert match,'C enum missing: '+name
    value=-1;out={}
    for item in match[1].split(','):
        item=item.strip()
        if not item:continue
        entry=re.fullmatch(r'([A-Za-z_]\w*)\s*(?:=\s*(0[xX][0-9A-Fa-f]+|[0-9]+)[uUlL]*)?',item)
        assert entry,'Unsupported C enum expression: '+item
        value=int(entry[2],0) if entry[2] else value+1
        assert entry[1] not in out
        out[entry[1]]=value
    return out
def define(text,name):
    m=re.search(r'^\s*#define\s+'+re.escape(name)+r'\s+(0[xX][0-9A-Fa-f]+|[0-9]+)[uUlL]*\s*$',text,re.M)
    assert m,'C numeric define missing: '+name
    return int(m[1],0)
def check(source_root=None):
    repo=Path(source_root) if source_root else P.parents[1]
    protocol=(repo/'UI/hmi_dgus.h').read_text(encoding='utf-8')
    gui=(repo/'UI/hmi_gui.h').read_text(encoding='utf-8')
    expected=c_enum(protocol,'HmiGuiAction')
    expected.update({k:v for k,v in c_enum(protocol,'HmiKey').items() if k in (
        'HMI_KEY_NONE','HMI_KEY_BACK','HMI_KEY_SOFT_STOP','HMI_KEY_RECORD_FINISH')})
    events=list(csv.DictReader((P/'event_map.csv').open(encoding='utf-8-sig')))
    actual={e['symbol']:int(e['code'],0) for e in events}
    assert len(actual)==len(events) and actual==expected,'CSV/C event symbol/value mismatch'
    values=set(actual.values());assert len(values)==len(events),'Duplicate event numeric value'
    event_vp=define(protocol,'HMI_VP_GUI_EVENT')
    assert all(int(e['vp'],0)==event_vp and int(e['words'])==2 for e in events),'Event VP/word mismatch'
    for t in csv.DictReader((P/'touch_map.csv').open(encoding='utf-8-sig')):
        if t['existing_key']:assert int(t['existing_key']) in values and int(t['event_vp'],0)==event_vp
    used=set();status=set();texts=set();requests=[]
    status_vp=define(gui,'GUI_VP_STATUS');status_words=define(gui,'GUI_STATUS_WORDS')
    text_vp=define(gui,'GUI_VP_TEXT');fields=define(gui,'GUI_TEXT_FIELDS');text_words=define(protocol,'HMI_TEXT_WORDS')
    for row in csv.DictReader((P/'vp_map.csv').open(encoding='utf-8-sig')):
        start=int(row['vp'],0);count=int(row['words']);addresses=set(range(start,start+count))
        assert count>0 and max(addresses)<=0xffff and not used&addresses;used|=addresses
        if row['direction']=='screen_to_mcu':requests.append((start,count))
        elif count==1:status.add(start)
        else:assert count==text_words;texts.add(start)
    assert requests==[(event_vp,2)]
    assert status==set(range(status_vp,status_vp+status_words)),'CSV/C status layout mismatch'
    assert texts=={text_vp+i*text_words for i in range(fields)},'CSV/C text layout mismatch'
    pages=json.loads((P/'page_map.json').read_text());assert len(pages['main_pages'])==2 and not pages['native_project_validated']
    from screen_bridge_model import self_test
    result=self_test();result.update({'vp_nonoverlap':True,'event_ids_match':True,'C_source_loaded':True,'main_pages':2})
    return result
if __name__=='__main__':
    import argparse
    parser=argparse.ArgumentParser();parser.add_argument('--source-root',type=Path);args=parser.parse_args()
    print(json.dumps(check(args.source_root),indent=2))
