"""Prove actual compiled resource checks reject independently mutated defects."""
import argparse
import json
from pathlib import Path
from verify_native_resources import verify_compiled13,verify_compiled14,verify_compiled22,bin_file

def main():
    ap=argparse.ArgumentParser()
    ap.add_argument('--project',type=Path,required=True)
    ap.add_argument('--gui-root',type=Path,required=True)
    ap.add_argument('--fixtures',type=Path,required=True)
    args=ap.parse_args()
    args.fixtures.mkdir(parents=True,exist_ok=True)
    m=json.loads((args.project/'NATIVE_SOURCE_MANIFEST.json').read_text(encoding='utf-8'))
    originals={k:bin_file(args.project,k).read_bytes() for k in ('13','14','22')}
    first_text=next(offset for offset in range(0x4000,len(originals['14'])-31,32) if originals['14'][offset:offset+2]==b'\x5a\x11')
    normal=next(i for i in range(0,len(originals['13'])-47,48) if originals['13'][i+20:i+22]==bytes.fromhex('5600'))
    helper=next(i for i in range(0,len(originals['13'])-47,48) if originals['13'][i+18:i+22]==bytes.fromhex('0014574A'))
    cases=[('13','on_source_is_off',normal+18,bytes.fromhex('6600')),
           ('13','wrong_event_target',normal+20,bytes.fromhex('5020')),
           ('13','short_event_length',normal+23,b'\x16'),
           ('13','release_disabled',normal+33,b'\x00'),
           ('13','unexpected_function',normal+15,b'\x05'),
           ('13','helper_wrong_source',helper+18,bytes.fromhex('0015')),
           ('13','helper_wrong_target',helper+20,bytes.fromhex('574B')),
           ('13','helper_wrong_key',helper+2,bytes.fromhex('FFDE')),
           ('13','helper_release_enabled',helper+33,b'\x01'),
           ('13','helper_wrong_length',helper+23,b'\x06'),
           ('14','wrong_font',first_text+25,b'\x16'),
           ('14','wrong_encoding',first_text+28,b'\x02'),
           ('14','historical_vp',first_text+6,bytes.fromhex('5300')),
           ('14','out_of_bounds',first_text+18,bytes.fromhex('0384')),
           ('14','wrong_textbox_height',first_text+20,(int.from_bytes(originals['14'][first_text+20:first_text+22],'big')+1).to_bytes(2,'big')),
           ('14','unexpected_spacing',first_text+29,b'\x01'),
           ('22','active_stored_permit',0x6600*2+22,b'\x01')]
    results=[]
    for kind,name,offset,replacement in cases:
        b=bytearray(originals[kind]);b[offset:offset+len(replacement)]=replacement
        f=args.fixtures/(f'expected_bad_{kind}_{name}.bin');f.write_bytes(b)
        try:
            if kind=='13':verify_compiled13(f,args.gui_root,m)
            elif kind=='14':verify_compiled14(f,m)
            else:verify_compiled22(f,m)
        except AssertionError as exc:
            results.append({'case':name,'result':'EXPECTED_REJECTION','reason':str(exc)})
        else: raise AssertionError('mutation was incorrectly accepted: '+name)
    out={'result':'PASS','mutations_rejected':len(results),'cases':results}
    (args.fixtures/'mutation_results.json').write_text(json.dumps(out,ensure_ascii=False,indent=2),encoding='utf-8')
    print(json.dumps(out,ensure_ascii=True,indent=2))

if __name__=='__main__':main()
