/* Read-only two-node enumeration, with an optional signed dual-position bench profile. */
#include <math.h>
#include "consumer_board.h"
typedef struct {
    uint32_t id;
    uint8_t uid[8];
    uint32_t mask,mode;
    float voltage,angle,speed,iq,lim_i,lim_spd,loc_kp,spd_kp,spd_ki;
} Device;
typedef struct {
    uint32_t tag,count,ecr,psr;
    Device d[2];
} Inventory;
_Static_assert(sizeof(Inventory)==128,"pair wire size");
static Inventory inv;
static const uint8_t zeros[8]={0};
static bool response(uint8_t id,uint8_t uid[8],uint32_t timeout){
    uint32_t ident;
    drain();
    if(!tx8((host(id)<<8)|id,zeros))return false;
    uint32_t t=HAL_GetTick();
    while(HAL_GetTick()-t<timeout){
        if(rx8(&ident,uid) && ident==(((uint32_t)id<<8)|0xfeu))return true;
    }
    return false;
}
static void enumerate(void){
    memset(&inv,0,sizeof inv);
    inv.tag=0x52494150u;
    for(uint32_t k=1;k<=255;k++){
        uint8_t uid[8],id=k%255;
        if(response(id,uid,4)){
            if(inv.count<2){
                Device *m=&inv.d[inv.count];
                m->id=id;
                memcpy(m->uid,uid,8);
            }
            ++inv.count;
        }
        if((bus.Instance->ECR&255u)>=24u || inv.count>2)break;
    }
    inv.psr=bus.Instance->PSR;
    for(unsigned i=0;i<inv.count && i<2;i++){
        const uint16_t regs[]={0x7005,0x701c,0x7019,0x701b,0x701a,0x7018,0x7017,0x701e,0x701f,0x7020};
        Device *m=&inv.d[i];
        uint8_t check[8];
        if(!response(m->id,check,8) || memcmp(check,m->uid,8))continue;
        for(unsigned j=0;j<10;j++){
            uint32_t raw;
            if(read_reg(m->id,regs[j],&raw)){
                m->mask|=1u<<j;
                memcpy((uint8_t*)m+16+4*j,&raw,4);
            }
        }
    }
    inv.ecr=bus.Instance->ECR;
}
#ifdef R8_DUAL
#include "dual.inc"
#endif
MotionProgramResult CyberGear_Query(uint8_t *extra,size_t *len){
    if(!up||echo_count!=16||HAL_RCC_GetPCLK1Freq()!=60000000u)return MOTION_PROGRAM_BUS_ERROR;
#ifdef R8_DUAL
#ifdef R8_TUNE
    if(!CyberGear_Busy() && trace_page(extra)){*len=256;return MOTION_PROGRAM_OK;}
#endif
    if(!CyberGear_Busy())enumerate();
#ifdef R8_TUNE
    if(page==UINT32_MAX){page=1;finished=HAL_GetTick();}
#endif
    append_pair(extra+128);
    *len=256;
#else
    enumerate();
    *len=128;
#endif
    memcpy(extra,&inv,128);
    return MOTION_PROGRAM_OK;
}
