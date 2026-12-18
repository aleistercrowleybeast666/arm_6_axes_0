/* Position-bounded speed-loop comparisons, then position steps. No Ki or
 * current-limit writes. Save both directions of the first pair locally. */
typedef struct {uint16_t t; int16_t q,w,iq;} Sample;
typedef struct {Sample motor[2];} Point;
#define PAGE_POINTS 15u
#define PAGES_PER_LEG 8u
static Point traces[2][PAGES_PER_LEG*PAGE_POINTS] __attribute__((section(".ccm")));
static uint32_t npoint[2],page,finished,zero;
static uint16_t onset[2],near90[2],settled[2];
static float sum[2],mae[2];
static bool gains(unsigned j,bool apply){
    AxisRecord *a=r.axis+j;
    bool ok=write_f(j,0x701e,apply?a->loc:inv.d[j].loc_kp,false);
    if(!write_f(j,0x701f,apply?a->spd100*.01f:inv.d[j].spd_kp,false))ok=false;
    return ok&&match(j,0x7020,.002f,.0000005f);
}
// DWT ticks from just before the CAN setpoint frames, in 0.1 ms units.
static void record(unsigned j,float q,float w,float iq,uint32_t tick,bool at_rest){
    AxisRecord *a=r.axis+j;
    uint32_t dt=(tick-zero)/12000u;
    if(r.legs<2 && npoint[r.legs]<PAGES_PER_LEG*PAGE_POINTS){
        Sample *s=&traces[r.legs][npoint[r.legs]].motor[j];
        *s=(Sample){dt,(int16_t)(q*5000.f),(int16_t)(w*500.f),(int16_t)(iq*1000.f)};
        if(j)npoint[r.legs]++;
    }
    if(!onset[j] && q>=.0174533f)onset[j]=dt;
    if(!near90[j] && (CRUISE?w>=10.8f:q>=HALF_TURN*.9f))near90[j]=dt;
    if(!at_rest)settled[j]=0;
    else if(!settled[j])settled[j]=dt;
    if(CRUISE && dt>=600 && dt<=2000 && q<2.65f){
        sum[j]+=w;
        mae[j]+=fabsf(12.f-w);
        a->count++;
        a->avg=(uint16_t)(1000.f*sum[j]/a->count);
        a->tail=(uint16_t)(1000.f*mae[j]/a->count);
    }
}
static void finish_leg(void){
    EACH{
        AxisRecord *a=r.axis+j;
        if(onset[j]>a->onset)a->onset=onset[j];
        if(near90[j]>a->t90)a->t90=near90[j];
        if(settled[j]>a->settle)a->settle=settled[j];
        uint16_t tail=settled[j]-near90[j];
        if(!CRUISE && tail>a->tail)a->tail=tail;
        onset[j]=near90[j]=settled[j]=0;
    }
}
// Only drained after a fresh idle inventory has confirmed stop. No CAN writes.
static bool trace_page(uint8_t *extra){
    if(!page||page==UINT32_MAX||HAL_GetTick()-finished>45000u)return false;
    unsigned ix=page-1,leg=ix/PAGES_PER_LEG,k=ix%PAGES_PER_LEG;
    uint32_t header[]={0x45435254u,r.stage,ix,npoint[leg]};
    memcpy(extra,header,16);
    memcpy(extra+16,&traces[leg][k*PAGE_POINTS],240);
    if(++page>2*PAGES_PER_LEG)page=0;
    return true;
}
static bool parameters(uint32_t *p){
    if(p[6]!=(p[3]==LAST_STAGE?4u:1u)||p[7]!=(p[3]<=2?12u:30u))return false;
    EACH{
        unsigned l=p[8+j]/1000u,s=p[8+j]%1000u;
        if(l<30||l>60||s<85||s>120||(p[3]<=2 && l!=30))return false;
    }
    return true;
}
static void init_tune(uint32_t *p){
    page=finished=0;
    memset(traces,0,sizeof traces);
    EACH{
        npoint[j]=0;
        sum[j]=mae[j]=0;
        r.axis[j].loc=p[8+j]/1000;
        r.axis[j].spd100=p[8+j]%1000;
        r.axis[j].origin=inv.d[j].angle;
    }
}
