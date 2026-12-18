static void fail(uint32_t reason){
    r.code=reason;
    if(!restore())r.code+=100;
    r.phase=QUIET;
}
static bool dispatch_goals(void){
    uint32_t left=ACTIVE;
    drain();
    // Adjacent frames on the same bus. Check both replies, whichever arrives first.
    BOTH_IF_SELECTED{
        uint8_t d[8]={0x16,0x70};
        memcpy(d+4,&goal[j],4);
        if(!tx8(cmd(j,18),d))return false;
    }
    uint32_t t=HAL_GetTick();
    while(left && HAL_GetTick()-t<10u){
        uint32_t id;uint8_t d[8];
        if(!rx8(&id,d))continue;
        if((id>>24)==21u || ((d[6]<<8)|d[7])>=550)return false;
        EACH if((left&(1u<<j)) && feedback(j,id,true))left&=~(1u<<j);
    }
    if(left)return false;
    BOTH_IF_SELECTED if(!match(j,0x7016,goal[j],.002f))return false;
    return sound();
}
static void begin_leg(void){
    if(!r.stage || r.stage>LAST_STAGE || r.legs>=LEGS || HAL_GetTick()-r.ticket>4800u){fail(11);return;}
    BOTH_IF_SELECTED{
        goal[j]=r.axis[j].origin+((r.legs&1)?0.f:HALF_TURN);
        if(!setup(j)||fabsf(fabsf(goal[j]-base_angle[j])-HALF_TURN)>.035f){fail(12+j);return;}
    }
    if(!timer_start(ACTIVE)){fail(14);return;}
    BOTH_IF_SELECTED{
        r.disabled&=~(1u<<j);
        if(!exchange(j,3,0,0,true)){fail(15+j);return;}
    }
    HAL_Delay(12);
    BOTH_IF_SELECTED{
        if(!write_f(j,0x7016,base_angle[j],true)||!match(j,0x7019,base_angle[j],.012f)||
           !match(j,0x701b,0,.35f)||!write_f(j,0x7017,V_LIMIT,true)||
#ifdef R8_TUNE
           !match(j,0x701e,r.axis[j].loc,.01f)||!match(j,0x701f,r.axis[j].spd100*.01f,.001f)||
           !match(j,0x7020,.002f,.0000005f)||
#else
           !match(j,0x7020,BENCH_KI,.0000005f)||
#endif
           !match(j,0x7018,inv.d[j].lim_i,.01f)){
            fail(17+j);return;
        }
    }
    stable=0;
    leg_start=last_poll=HAL_GetTick();
#ifdef R8_TUNE
    zero=DWT->CYCCNT;
#endif
    if(!dispatch_goals()){fail(19);return;}
    r.phase=DRIVE;
}
static void acquire(uint32_t t){
    bool still=true;
    float sign=(r.legs&1u)?-1.f:1.f;
    BOTH_IF_SELECTED{
        AxisRecord *a=r.axis+j;
        float v,s,iq,pos;
        if(!rf(j,0x7019,&pos)||!rf(j,0x701b,&s)){fail(20+j);return;}
#ifdef R8_TUNE
        uint32_t tick=DWT->CYCCNT;
#else
        a->position=pos;
#endif
        if(!rf(j,0x701a,&iq)||!rf(j,0x701c,&v)||!sound()){fail(20+j);return;}
        if(fabsf(iq)>a->peak_iq)a->peak_iq=fabsf(iq);
        if(fabsf(s)>a->peak_speed)a->peak_speed=fabsf(s);
#ifndef R8_TUNE
        if(v<a->min_v)a->min_v=v;
        if(v>a->max_v)a->max_v=v;
#endif
        float travel=(pos-base_angle[j])*sign;
        float over=(pos-goal[j])*sign;
        if(over>a->overshoot)a->overshoot=over;
        if(v<19.f||v>26.5f||fabsf(s)>32.f||travel<-.10f||over>OVER_LIMIT ||
           (t>400u && travel<.10f)){fail(22+j);return;}
        bool at_rest=fabsf(over)<=.00873f && fabsf(s)<=.22f;
        if(!at_rest)still=false;
#ifdef R8_TUNE
        record(j,travel,s*sign,iq*sign,tick,at_rest);
#endif
    }
    r.samples++;
    if(!still)stable=0;
    else if(!stable)stable=t;
    else if(t-stable>=120u){
        if(!restore()){r.code=124;r.phase=QUIET;return;}
#ifdef R8_TUNE
        finish_leg();
#endif
        if(t>r.ms)r.ms=t;
        r.phase=REST;
        rest_at=0;
        last_poll=HAL_GetTick();
    }
}
static void cycle_poll(void){
    if(r.phase==QUIET)return;
    uint32_t t=HAL_GetTick();
    if(t-started>43000){fail(30);return;}
    if(r.phase==BEGIN){begin_leg();return;}
    if(r.phase==DRIVE){
        if(expired||t-leg_start>1750u){fail(31);return;}
        if(t-last_poll>=2u){
            last_poll=t;
            acquire(t-leg_start);
        }
        return;
    }
    if(t-last_poll<20u)return;
    last_poll=t;
    bool still=true;
    EACH{
        AxisRecord *a=r.axis+j;
        float speed,iq,pos;
        if(!rf(j,0x7019,&pos)||!rf(j,0x701b,&speed)||!rf(j,0x701a,&iq)||
           fabsf(pos-(SELECTED?goal[j]:a->origin))>.025f ||
           fabsf(iq)>.18f||!sound()){fail(32+j);return;}
        if(fabsf(speed)>.25f)still=false;
#ifndef R8_TUNE
        a->position=pos;
#endif
        a->end[r.legs]=(int16_t)((pos-a->origin)*5729.57795f);
    }
    if(t-leg_start>4600u){fail(34);return;}
    if(!still)rest_at=0;
    else if(!rest_at)rest_at=t;
    else if(t-rest_at>=2000u){
        if(++r.legs==LEGS){
#ifdef R8_TUNE
            // Apply chosen volatile gains only after both drives are off.
            if(r.stage==LAST_STAGE){
                configured=3;
                EACH if(!verify_node(j)||!off(j)||!gains(j,true)){fail(35+j);return;}
                configured=0;
            }
            page=UINT32_MAX;
#endif
            r.phase=QUIET;next_stage++;
        }
        else r.phase=BEGIN;
    }
}
// Each trial needs its own signed command in this boot session.
int CyberGear_SignedPulse(const uint8_t *body){
    uint32_t p[10];
    memcpy(p,body+24,40);
#ifdef R8_TUNE
    if(memcmp(body,"DUALTUN1",8)||!parameters(p))return 41;
#else
    if(memcmp(body,"DUALPOS1",8)||p[6]!=4||p[7]!=30||p[8]!=1800||p[9]!=0)return 41;
#endif
    if(!r.ticket||HAL_GetTick()-r.ticket>9000u||
       memcmp(body+8,keys,16)||p[0]!=ConsumerBoard_GetBootId()||p[1]!=r.ticket||
       p[2]!=APP_VERSION||p[3]!=next_stage||p[3]>LAST_STAGE||p[4]!=180||p[5]!=2000||
       r.code||CyberGear_Busy())return 41;
    if(!valid_start())return 42;
    memset(&r,0,sizeof r);
    r.stage=p[3];
    r.disabled=3;
#ifdef R8_TUNE
    init_tune(p);
#else
    EACH{
        r.axis[j].origin=r.axis[j].position=inv.d[j].angle;
        r.axis[j].min_v=r.axis[j].max_v=inv.d[j].voltage;
    }
#endif
    if(!r.stage){
#ifdef R8_TUNE
        CoreDebug->DEMCR|=CoreDebug_DEMCR_TRCENA_Msk;
        DWT->CTRL|=DWT_CTRL_CYCCNTENA_Msk;
        uint32_t check=DWT->CYCCNT;
        HAL_Delay(2);
        if(DWT->CYCCNT==check)return 43;
#endif
        if(!timer_start(0))return 43;
        uint32_t start=HAL_GetTick();
        while(!expired && HAL_GetTick()-start<2050u){}
        r.ms=HAL_GetTick()-start;
        if(!expired||r.ms<1999||r.ms>2001){fail(1);return 44;}
        EACH if(!setup(j)||!write_f(j,0x7017,V_LIMIT,false)){fail(2+j);return 45;}
        if(!restore()){r.code=104;return 46;}
        next_stage=1;
    }else{
        started=r.ticket=HAL_GetTick();
        r.phase=BEGIN;
    }
    return 0;
}
