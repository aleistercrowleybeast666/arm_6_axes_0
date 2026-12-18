"""Rebuild from the known main revision without modifying the user's checkout."""
from identity import ROOT,credentials,UID
from pathlib import Path
import os,struct,subprocess as sp,sys,hashlib
os.chdir(ROOT)
REPO=ROOT.parents[1]
DEP=REPO/'build/consumer-g474/_deps'
B=ROOT/'build'
SRC=B/'g474-src'
REV='0e350657e5c51753d3953f8283fdd41fa7ce551a'
SIGN_SOURCES=['stm/verify.c','third_party/monocypher/monocypher.c','third_party/monocypher/optional/monocypher-ed25519.c']
INC=['build','third_party/monocypher','third_party/monocypher/optional']
SLOTS={'A':0x08008800,'B':0x08040800}
def run(*args):
    sp.run(list(map(str,args)),check=True)
def patch(p,old,new):
    s=p.read_text()
    if s.count(old)!=1: raise RuntimeError(f'Wrong baseline in {p}')
    p.write_text(s.replace(old,new))
def prepare(pulse=False,speed=False,position=False,pins=False,pair=False,dual=False,tune=False):
    SRC.mkdir(parents=True,exist_ok=True)
    run('git','-C',REPO,'archive','--format=tar','--output='+str(B/'g474.tar'),REV,
        'Consumer','Track','RobotMath','RobotMotion','BSP','Drivers/CMSIS/Include','cmake','CMakeLists.txt')
    run('tar','-xf',B/'g474.tar','-C',SRC)
    d=SRC/'Consumer/board_g474'
    patch(d.parent/'consumer_link.c','#include "consumer_link.h"','#include "consumer_link.h"\n#include "r8_update.h"')
    patch(d.parent/'consumer_link.c','    switch (command) {','    if(command>=0x30 && command<=0x36) return R8_Update(command,data,length,extra,extra_len);\n    switch (command) {')
    patch(d/'consumer_board.c','        ConsumerLink_Poll();','        ConsumerLink_Poll();\n        R8_ResetIfInstalled();')
    f=d/'consumer_board.c'
    f.write_text('#include "r8_update.h"\n'+f.read_text())
    (d/"moteus_bus.c").write_bytes((ROOT/"stm"/("pins.c" if pins else "cybergear.c")).read_bytes())
    cm=d/'CMakeLists.txt'
    patch(cm,'/stm32g474re.ld','/r8_${APP_SLOT}.ld')
    def paths(src):return ' '.join('"'+(ROOT/s).as_posix()+'"' for s in src)
    with cm.open('a') as c:
        c.write('\ntarget_sources(consumer_g474_no_j3 PRIVATE ../../RobotMath/robot_fk.c '+paths(['stm/r8_update.c']+SIGN_SOURCES)+')\n')
        c.write('target_include_directories(consumer_g474_no_j3 PRIVATE '+paths(['stm']+INC)+')\n')
        c.write('target_compile_definitions(consumer_g474_no_j3 PRIVATE APP_VERSION=${APP_VERSION}u APP_BASE=${APP_BASE}u)\n')
        if pair:c.write("target_compile_definitions(consumer_g474_no_j3 PRIVATE R8_PAIR=1)\n")
        if tune:c.write("target_compile_definitions(consumer_g474_no_j3 PRIVATE R8_TUNE=1)\n")
        if dual:c.write("target_compile_definitions(consumer_g474_no_j3 PRIVATE R8_DUAL=1)\n")
        if position:c.write("target_compile_definitions(consumer_g474_no_j3 PRIVATE R8_POSITION=1)\n")
        if speed:c.write("target_compile_definitions(consumer_g474_no_j3 PRIVATE R8_CYCLES=1)\n")
        if pulse:c.write('target_compile_definitions(consumer_g474_no_j3 PRIVATE R8_SINGLE_PULSE=1)\n')
        c.write('target_compile_options(consumer_g474_no_j3 PRIVATE -fno-strict-aliasing)\n')
    for slot,base in SLOTS.items():
        ld=(d/'stm32g474re.ld').read_text().replace('0x08000000, LENGTH = 512K',hex(base)+', LENGTH = 36768')
        if tune:
            ld=ld.replace('    RAM (rwx)', '    CCM (rw) : ORIGIN = 0x10000000, LENGTH = 32K\n    RAM (rwx)')
            ld=ld.replace('    .bss (NOLOAD)', '    .ccm (NOLOAD) : { *(.ccm) } > CCM\n    .bss (NOLOAD)')
        (d/f'r8_{slot}.ld').write_text(ld)
    pub=credentials()[0].public_key().public_bytes_raw()
    (B/'trusted.h').write_text('static const unsigned char trust_key[32]={'+','.join(map(str,pub))+'};\n')
def boot():
    flags='-mcpu=cortex-m4 -mfpu=fpv4-sp-d16 -mfloat-abi=hard -mthumb -Os -ffunction-sections -fdata-sections -fno-strict-aliasing -Wall -Wextra -Werror -std=gnu11 -nostartfiles --specs=nano.specs --specs=nosys.specs -Wl,--gc-sections -Wl,-Map=build/boot.map -T stm/boot.ld'.split()
    run('arm-none-eabi-gcc',*flags,*['-I'+d for d in INC+[(REPO/'Drivers/CMSIS/Include').as_posix(),(DEP/'g4_device-src/Include').as_posix()]],
        'stm/startup.c','stm/boot.c',*SIGN_SOURCES,'-lm','-o','build/boot.elf')
    run('arm-none-eabi-size','build/boot.elf')
    run('arm-none-eabi-objcopy','-O','binary','build/boot.elf','build/boot.bin')
def app(slot,version):
    base=SLOTS[slot]
    d=B/('g4'+slot+str(version))
    run('cmake','-S',SRC,'-B',d,'-G','Ninja','-DCMAKE_TOOLCHAIN_FILE='+(SRC/'cmake/arm-gcc.cmake').as_posix(),
        '-DARM_BUILD_CONSUMER_G474=ON','-DCMAKE_BUILD_TYPE=MinSizeRel','-DAPP_SLOT='+slot,
        '-DAPP_VERSION='+str(version),'-DAPP_BASE='+hex(base),
        *['-DFETCHCONTENT_SOURCE_DIR_G4_'+k.upper()+'='+(DEP/f'g4_{k}-src').as_posix() for k in ['device','hal'] if (DEP/f'g4_{k}-src').is_dir()])
    run('cmake','--build',d,'--target','consumer_g474_no_j3','-j','6')
    binary=(d/'consumer_g474_no_j3.bin').read_bytes()
    sptr,pc=struct.unpack_from('<II',binary)
    if sptr!=0x20018000 or not (pc&1 and base<pc<base+len(binary)) or len(binary)>36768:raise ValueError('slot bounds')
    data=struct.pack('<8sIII12s',b'LQR8G474',version,base,len(binary),UID)+binary
    key=credentials()[0]
    pkg=key.sign(data)+data
    key.public_key().verify(pkg[:64],data)
    out=B/f'{slot}{version}.lqr8'
    out.write_bytes(pkg)
    print(out.name,'pkg',len(pkg),'sha256',hashlib.sha256(pkg).hexdigest())
    if slot=='A' and version==1:
        loader=(B/'boot.bin').read_bytes()
        if len(loader)>30720:raise ValueError('boot bounds')
        (B/'first.bin').write_bytes(loader.ljust(0x8800-96,b'\xff')+pkg)
if __name__=='__main__':
    tune='--tune' in sys.argv
    dual=tune or '--dual' in sys.argv
    pair=dual or '--discover' in sys.argv
    pins='--pins' in sys.argv
    position='--position' in sys.argv
    speed='--speed' in sys.argv or position or dual
    if sum(a in ('--speed','--pulse','--position','--pins','--discover','--dual','--tune') for a in sys.argv)>1:raise SystemExit('Choose a single test profile')
    pulse='--pulse' in sys.argv or speed
    names=[n for n in sys.argv[1:] if n not in ('--pulse','--speed','--position','--pins','--discover','--dual','--tune')]
    if (pulse or pins or pair) and len(names)!=1:raise SystemExit('Supply one slot/version for the test profile')
    prepare(pulse,speed,position,pins,pair,dual,tune)
    boot()
    for name in names or ['A1','B2','A3']:
        app(name[0],int(name[1:]))
