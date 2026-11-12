"""Export only VP/key assignments that are present in the verified firmware source."""
from pathlib import Path
import argparse
import csv
import hashlib
import json
import re
import subprocess
import sys

ROOT=Path(__file__).resolve().parent
def output_csv(name,rows):
    with (ROOT/name).open('w',encoding='utf-8-sig',newline='') as fp:
        w=csv.DictWriter(fp,fieldnames=rows[0].keys());w.writeheader();w.writerows(rows)

def main():
    parser=argparse.ArgumentParser();parser.add_argument('--repo',type=Path,required=True);args=parser.parse_args()
    repo=args.repo.resolve()
    header=(repo/'UI/hmi_dgus.h').read_text(encoding='utf-8')
    defs={name:int(value,0) for name,value in re.findall(r'#define\s+(HMI_\w+)\s+(0x[0-9A-Fa-f]+|\d+)U?',header)}
    assert defs['HMI_VP_EVENT']==0x5000 and defs['HMI_VP_STATUS']==0x5100 and defs['HMI_VP_TEXT']==0x5200
    assert defs['HMI_STATUS_WORDS']==16 and defs['HMI_TEXT_WORDS']==32
    fields=[('protocol_version','0x0100','协议常量'),('context_token','uint16','当前上下文令牌'),
            ('local_ui_page','UiPage','逻辑页，不能直接当物理图片号'),('selected_render_row','uint16 0..3','不是列表绝对索引；flags bit0 判有效'),
            ('startup','StartupState','启动状态'),('robot','RobotState','机器人状态'),('operation','OperationState','操作状态'),
            ('last_command_result','ArmResult','最近命令结果，不是 fault_reason'),('flags','uint16 bitfield','位定义见 GUI_SPEC.md'),
            ('progress_percent','uint16','执行百分比'),('custom_count','uint16','个人轨迹数量'),('storage_error','TrackResult','存储错误'),
            ('command_revision_low','uint16','命令版本低字'),('command_revision_high','uint16','命令版本高字'),
            ('online_motors','uint16 0..6','在线电机数'),('recorded_samples','uint16','录制样本数')]
    rows=[{'vp':'0x5000','words':2,'direction':'screen_to_mcu','name':'context_token,key','encoding':'two uint16 BE',
           'implementation':'existing_contract_screen_bridge_missing','note':'一次 0x83 双词回传；单词控件不满足合同'}]
    for offset,(name,encoding,note) in enumerate(fields):
        rows.append({'vp':f'0x{0x5100+offset:04X}','words':1,'direction':'mcu_to_screen','name':name,'encoding':encoding,'implementation':'implemented','note':note})
    for row in range(4):
        rows.append({'vp':f'0x{0x5200+row*32:04X}','words':32,'direction':'mcu_to_screen','name':f'menu_line_{row}','encoding':'UTF-16BE BMP; FFFF padding','implementation':'implemented','note':'文本由当前状态覆盖渲染，不能按固定菜单标题猜解析'})
    output_csv('vp_map.csv',rows)
    keys=[('HMI_KEY_NONE','释放/空闲','当前 token 匹配；仅解锁菜单按下，不是点动停止'),
          ('HMI_KEY_NEXT','下一个','菜单导航'),('HMI_KEY_PREVIOUS','上一个','菜单导航'),
          ('HMI_KEY_CONFIRM','编码器确认','运动中触发软停；停止确认不自动续跑'),('HMI_KEY_BACK','返回','录制中取消/丢弃'),
          ('HMI_KEY_SOFT_STOP','软件停止','合法双词帧可使用旧 token；不替代硬件急停'),
          ('HMI_KEY_RECORD_FINISH','结束并保存','只在 OP_RECORDING 接受；真实手拖后端未配置')]
    output_csv('event_map.csv',[{'key_code':i,'symbol':name,'label':label,'vp':'0x5000','words':2,'constraint':note} for i,(name,label,note) in enumerate(keys)])
    sys.path.insert(0,str(repo/'tools'))
    from dgus_hmi_frame import event_frame
    frame_rows=[]
    for key,(name,label,note) in enumerate(keys):
        frame_rows.append({'token':'0x0002','key':key,'symbol':name,'with_crc':event_frame(2,key,True).hex(' ').upper(),'without_crc':event_frame(2,key,False).hex(' ').upper(),'note':'离线样例，实际 token 必须来自 MCU'})
    output_csv('event_frames.csv',frame_rows)
    literals=''.join(re.findall(r'"((?:\\.|[^"\\])*)"', '\n'.join((repo/rel).read_text(encoding='utf-8') for rel in ['UI/ui_strings.c','UI/local_ui.c'])))
    (ROOT/'resources/runtime_text_glyphs.txt').write_text(''.join(sorted(set(literals))),encoding='utf-8')
    tracked=subprocess.check_output(['git','-C',str(repo),'ls-files','-z']).decode().split('\0')
    audit={'head':subprocess.check_output(['git','-C',str(repo),'rev-parse','HEAD']).decode().strip(),
           'branch':subprocess.check_output(['git','-C',str(repo),'branch','--show-current']).decode().strip(),
           'tracked_sha256':{name:hashlib.sha256((repo/name).read_bytes()).hexdigest() for name in tracked if name and (repo/name).is_file()}}
    (ROOT/'source_audit.json').write_text(json.dumps(audit,indent=2),encoding='utf-8')
    print(json.dumps({'existing_vp_rows':len(rows),'event_keys':len(keys),'source_commit':audit['head']}))

if __name__=='__main__':main()
