// Only for the R8 no-J3 bench image. No motion callbacks or arbitrary address writes.
#include "platform.h"
#include "consumer_board.h"
#include "r8_update.h"
#include "robot_fk.h"
#include "robot_geometry.h"
#include "track_format.h"
#include <math.h>
#if !defined(MOTEUS_BUS_HAS_J3) || MOTEUS_BUS_HAS_J3
#error Not permitted on motion-enabled builds
#endif
#define MAX_PACKAGE 36864u
#define INACTIVE ((APP_BASE==SLOT_A)?SLOT_B:SLOT_A)
#define ERRMASK (FLASH_SR_OPERR|FLASH_SR_PROGERR|FLASH_SR_WRPERR|FLASH_SR_PGAERR|FLASH_SR_SIZERR|FLASH_SR_PGSERR|FLASH_SR_MISERR|FLASH_SR_FASTERR|FLASH_SR_RDERR)
static uint8_t staging[MAX_PACKAGE] __attribute__((aligned(8)));
static uint32_t size,offset,reset_after;
static bool installed;
static bool fk_ok(void){
    JointVec6f q;
    RobotPose p;
    return RobotGeometry_GetFrozenPose(ROBOT_CAKE_APPROACH,&q)==ARM_OK &&
           RobotFK_Solve(&q,&p)==ARM_OK && fabsf(p.position_mm.x-500.f)<0.1f &&
           fabsf(p.position_mm.y)<0.1f && fabsf(p.position_mm.z-210.f)<0.1f;
}
static bool ready(void){
    MotionProgramState s=MotionProgram_GetStatus().state;
    return !installed && !ConsumerBoard_CanExecute() && !ConsumerBoard_CanTeach() &&
           (s==MOTION_PROGRAM_IDLE||s==MOTION_PROGRAM_READY||s==MOTION_PROGRAM_DONE) &&
           (FLASH->OPTR&FLASH_OPTR_DBANK) && SCB->VTOR==APP_BASE &&
           *(volatile uint16_t*)FLASHSIZE_BASE==512;
}
static bool power(void){
    return (PWR->CR2 & PWR_CR2_PVDE) && !(PWR->SR2&PWR_SR2_PVDO);
}
static bool finish(void) {
    while(FLASH->SR&FLASH_SR_BSY){}
    uint32_t sr=FLASH->SR;
    FLASH->SR=ERRMASK|FLASH_SR_EOP;
    // Polling mode: like HAL FLASH_WaitForLastOperation, EOP is optional.
    return !(sr&ERRMASK);
}
static bool install(void){
    if(!ready()||!power()||(FLASH->SR&FLASH_SR_BSY))return false;
    uint32_t dest=INACTIVE-96;
    uint32_t last=(dest+size-1u)&~2047u;
    if(last>=INACTIVE+MAX_PACKAGE)return false;
    uint32_t acr=FLASH->ACR;
    FLASH->ACR=acr&~(FLASH_ACR_ICEN|FLASH_ACR_DCEN);
    FLASH->ACR|=FLASH_ACR_ICRST|FLASH_ACR_DCRST;
    FLASH->ACR&=~(FLASH_ACR_ICRST|FLASH_ACR_DCRST);
    if(FLASH->CR&FLASH_CR_LOCK){FLASH->KEYR=0x45670123;FLASH->KEYR=0xcdef89ab;}
    bool ok=!(FLASH->CR&FLASH_CR_LOCK);
    FLASH->SR=ERRMASK|FLASH_SR_EOP;
    // Invalidate the target descriptor first. No writes to the running bank.
    for(uint32_t addr=INACTIVE-2048u;ok && addr<=last;addr+=2048u){
        if(!power()){ok=false;break;}
        uint32_t page=(addr&0x3ffffu)>>11;
        FLASH->CR=FLASH_CR_PER|(page<<FLASH_CR_PNB_Pos)|(addr>=0x08040000u?FLASH_CR_BKER:0);
        FLASH->CR|=FLASH_CR_STRT;
        ok=finish();FLASH->CR=0;
        for(uint32_t x=addr;ok && x<addr+2048;x+=4)
            if(*(volatile uint32_t*)x!=UINT32_MAX)ok=false;
    }
    uint32_t padded=(size+7u)&~7u;
    memset(staging+size,255,padded-size);
    // Descending order writes the signature last. A partial image fails verification.
    for(uint32_t end=padded;ok && end;end-=8){
        uint32_t i=end-8;
        if(!power()){ok=false;break;}
        volatile uint32_t *p=(volatile uint32_t*)(dest+i);
        FLASH->CR=FLASH_CR_PG;
        uint32_t saved=__get_PRIMASK();
        __disable_irq();
        p[0]=read32(staging+i); __ISB(); p[1]=read32(staging+i+4);
        __set_PRIMASK(saved);
        ok=finish();FLASH->CR=0;
        if(ok && memcmp((const void*)p,staging+i,8))ok=false;
    }
    FLASH->CR|=FLASH_CR_LOCK;
    FLASH->ACR=acr;
    return ok && image_verify((const uint8_t*)dest,size,INACTIVE,APP_VERSION)==0;
}
MotionProgramResult R8_Update(uint8_t op,const uint8_t* data,size_t len,uint8_t *extra,size_t *extra_len){
    if(op==0x30 && !len){
        uint32_t info[]={APP_VERSION,APP_BASE,fk_ok(),MAX_PACKAGE};
        memcpy(extra,info,sizeof info);*extra_len=sizeof info;
        return MOTION_PROGRAM_OK;
    }
    if(op==0x36 && !len && ready()){
        extern MotionProgramResult CyberGear_Query(uint8_t *,size_t *);
        return CyberGear_Query(extra,extra_len);
    }
#ifdef R8_CYCLES
    extern bool CyberGear_Busy(void);
    if(CyberGear_Busy())return MOTION_PROGRAM_BUSY;
#endif
    if(op==0x35 && len==8 && ready() && MotionProgram_GetStatus().state==MOTION_PROGRAM_READY){
        uint32_t n=read32(data+4);
        if(!n||n>256)return MOTION_PROGRAM_BAD_FORMAT;
        MotionProgramResult r=MotionProgram_ReadChunk(read32(data),extra,n);
        if(r==MOTION_PROGRAM_OK)*extra_len=n;
        return r;
    }
    if(!ready())return MOTION_PROGRAM_NOT_READY;
    if(op==0x31 && len==4){
        size=offset=0;
        uint32_t n=read32(data);
        if(n<160||n>MAX_PACKAGE)return MOTION_PROGRAM_FULL;
        size=n;
        return MOTION_PROGRAM_OK;
    }
    if(op==0x32 && len>4 && len<=260 && size && read32(data)==offset && len-4<=size-offset){
        memcpy(staging+offset,data+4,len-4);offset+=len-4;
        return MOTION_PROGRAM_OK;
    }
    if((op==0x33||op==0x34)&&offset==size&&size&&!len){
        RCC->APB1ENR1|=RCC_APB1ENR1_PWREN;(void)RCC->APB1ENR1;
        PWR->CR2=(PWR->CR2&~PWR_CR2_PLS)|(6u<<PWR_CR2_PLS_Pos)|PWR_CR2_PVDE;
        int err=image_verify(staging,size,INACTIVE,APP_VERSION);
#ifdef R8_SINGLE_PULSE
        // A distinct signed command carried in the authenticated S transport.
        // It is never a bootable app, never saved and never accepted by V.
        if(size==160 && read32(staging+72)==(0x80000000u|APP_VERSION)){
            extern int CyberGear_SignedPulse(const uint8_t *);
            if(!err && (op!=0x34 || !power() || !ready() || !fk_ok() ||
                MotionProgram_GetStatus().state!=MOTION_PROGRAM_IDLE))err=40;
            if(!err)err=CyberGear_SignedPulse(staging+96);
            memset(staging,0,160);
            size=offset=0;
            extra[0]=(uint8_t)err;*extra_len=1;
            return MOTION_PROGRAM_OK;
        }
#endif
        if(!err&&!vector_ok(staging,size,INACTIVE))err=4;
        if(!err && (!ready()||!fk_ok()||!power()))err=5;
        if(!err && op==0x34){
            if(!install())err=6;
            else{installed=true;reset_after=ConsumerBoard_GetTickMs()+180;}
        }
        size=offset=0;
        extra[0]=err;*extra_len=1;
        return MOTION_PROGRAM_OK;
    }
    return MOTION_PROGRAM_BAD_FORMAT;
}
void R8_ResetIfInstalled(void){
    if(installed&&(int32_t)(ConsumerBoard_GetTickMs()-reset_after)>=0)NVIC_SystemReset();
}
