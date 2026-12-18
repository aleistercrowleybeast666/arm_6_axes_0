// Fixed ID, 4 alternating pairs, no trajectory playback or auto-resume.
#ifdef R8_POSITION
#define CYCLE_TAG "POS4PAIR"
#define SETPOINT 180u
#define TARGET 3.14159265358979323846f
#define MODE 1u
#define REF 0x7016u
static float old_speed,goal;
static bool restore_speed;
#else
#define CYCLE_TAG "SPD4PAIR"
#define SETPOINT 200u
#define TARGET 20.94395102f
#define MODE 2u
#define REF 0x700au
#endif
static enum {IDLE,BEGIN,DRIVE,COAST,REST} phase;
static uint32_t started,last,rest_at,total_start,points;
static float baseline,old_limit;
bool CyberGear_Busy(void){return phase!=IDLE;}
static bool putf(uint16_t ix,float x){
    uint32_t word;
    memcpy(&word,&x,4);
    return tell(18,ix,word) && healthy();
}
static bool checked_float(uint16_t ix,float val){
    float actual;
    return putf(ix,val) && read_f(ix,&actual) && fabsf(actual-val)<.002f;
}
static bool change_mode(unsigned x){
    uint32_t mode;
    return tell(18,0x7005,x) && healthy() && !state() &&
        read_reg(BENCH_ID,0x7005,&mode) && (mode&255u)==x;
}
static bool disarm(void){
    // Coast by disabling first. Do not command an instantaneous reversal.
    report.disabled=stop_motor();
    if(!report.disabled)return false;
    TIM6->DIER=0;
    TIM6->CR1=0;
#ifdef R8_POSITION
    // Never command zero as an absolute angle. Keep the motor disabled.
    bool ok=!restore_speed || checked_float(0x7017,old_speed);
    if(ok)restore_speed=false;
#else
    bool ok=putf(REF,0.0f);
#endif
    if(!change_mode(0))ok=false;
    report.disabled=stop_motor();
    return ok && report.disabled && healthy();
}
#ifdef R8_POSITION
// Validate multi-turn target readback and the speed limit while disabled.
static bool position_dry(void){
    if(!read_f(0x7017,&old_speed) || old_speed<=0 || old_speed>30)return false;
    restore_speed=true;
    bool pass=change_mode(MODE) && checked_float(REF,report.p0) &&
        checked_float(0x7017,30.f) && !state();
    return disarm() && pass;
}
#endif
static void quit(uint32_t code){
    report.code=code;
    if(!disarm())report.code=report.disabled?51:52;
    phase=IDLE;
}
static void start_cycles(void){
    phase=BEGIN;
    challenge=total_start=HAL_GetTick();
    report.disabled=1;
}
static void start_leg(void){
    float speed,iq,v;
    unsigned n=report.timer;
    if(n>=8 || !verify_physical() || !healthy() || !read_f(0x701c,&v) ||
       v<20.f || v>25.5f || !read_f(0x7019,&baseline) ||
       !read_f(0x701b,&speed)||fabsf(speed)>.25f||
       !read_f(0x701a,&iq)||fabsf(iq)>.15f){quit(53);return;}
    if(!prepare_timer() || !stop_motor() || !healthy() ||
       !read_f(0x7018,&old_limit) || old_limit<=0.f || old_limit>23.f){quit(54);return;}
#ifdef R8_POSITION
    goal=report.p0+((n&1)?0.f:TARGET);
    if(fabsf(fabsf(goal-baseline)-TARGET)>.033f ||
       !read_f(0x7017,&old_speed)||old_speed<=0.f||old_speed>30.f){quit(70);return;}
    restore_speed=true;
    // Start at measured angle with a low setup speed; then validate the user's cap.
    if(!change_mode(MODE)||!checked_float(0x7017,.5f)||!checked_float(REF,baseline)){
#else
    if(!change_mode(MODE) || !checked_float(REF,0.f)){
#endif
        quit(55);return;
    }
    report.disabled=0;
    if(!tell(3,0,0)||!healthy()){quit(56);return;}
    HAL_Delay(12);
    float limit;
#ifdef R8_POSITION
    if(!checked_float(REF,baseline) || !read_f(0x7019,&report.pos) ||
       fabsf(report.pos-baseline)>.012f || !checked_float(0x7017,30.f)){quit(71);return;}
    if(!read_f(0x7018,&limit)
#else
    if(!putf(REF,0.f) || !read_f(0x7018,&limit)
#endif
        || fabsf(limit-old_limit)>.01f || state()!=2 || !read_f(0x701b,&speed) || fabsf(speed)>.3f){
        quit(57);return;
    }
    points=0;
    TIM6->DIER=TIM_DIER_UIE;
    started=last=HAL_GetTick();
    TIM6->CR1=TIM_CR1_OPM|TIM_CR1_CEN;
    phase=DRIVE;
#ifdef R8_POSITION
    if(!checked_float(REF,goal) || state()!=2){quit(58);return;}
#else
    if(!putf(REF,(n&1)?-TARGET:TARGET) || state()!=2){quit(58);return;}
#endif
}
static void sample_leg(uint32_t dt){
    float speed,iq,v;
    unsigned n=report.timer;
    if(!read_f(0x701b,&speed) || !read_f(0x701a,&iq) ||
       !read_f(0x701c,&v) || !read_f(0x7019,&report.pos) || !healthy()){quit(59);return;}
    report.samples++;
    if(fabsf(speed)>report.peak_speed)report.peak_speed=fabsf(speed);
    if(fabsf(iq)>report.peak_iq)report.peak_iq=fabsf(iq);
    if(v>report.max_v)report.max_v=v;
    if(v<report.min_v)report.min_v=v;
    float sign=(n&1)?-1.f:1.f;
    float travel=(report.pos-baseline)*sign;
    if(fabsf(iq)>report.trace[8+n])report.trace[8+n]=fabsf(iq);
    if(v<19.f || v>26.5f){quit(60);return;}
#ifdef R8_POSITION
    if(fabsf(speed)>32.f || travel<-.10f || travel>TARGET+.45f){quit(61);return;}
    if(dt>400u && travel<.1f){quit(62);return;}
    if(fabsf(report.pos-goal)<.00873f && fabsf(speed)<.22f){
        if(!points)points=dt;
        if(dt-points>=120u){
            report.active_ms+=dt;
            if(!disarm()){quit(65);return;}
            report.timer++;
            phase=COAST;
            rest_at=0;
            last=HAL_GetTick();
        }
    }else points=0;
#else
    if(sign*speed< -1.f || fabsf(speed)>26.f || travel<-.12f || travel>48.f){quit(61);return;}
    if(dt>700 && sign*speed<.70f*TARGET){quit(62);return;}
    if(dt>=900){
        ++points;
        report.trace[n]+=(speed-report.trace[n])/(float)points;
    }
#endif
}
static void cycle_poll(void){
    if(phase==IDLE)return;
    uint32_t now=HAL_GetTick();
    if(now-total_start>49000u){quit(63);return;}
    if(phase==BEGIN){
        // Reject stale supervision before every fresh enable.
        if(now-challenge>4800u || !challenge){quit(64);return;}
        start_leg();
        return;
    }
    if(phase==DRIVE){
        uint32_t dt=now-started;
        if(expired || dt>MAX_MS){
            report.active_ms+=dt;
#ifdef R8_POSITION
            quit(66);return; // a timer trip means the endpoint never settled
#else
            bool success=expired && points && dt>=MAX_MS-1u && dt<=MAX_MS+2u;
            if(!disarm()){quit(65);return;}
            if(!success){quit(66);return;}
            report.timer++;
            phase=COAST;
            rest_at=0;
            last=now;
#endif
        }else if(dt<=MAX_MS-24u && now-last>=2u){
            last=now;
            sample_leg(dt);
        }
        return;
    }
    if(now-last<20u)return;
    last=now;
    if(!read_f(0x701b,&report.post_speed)||!read_f(0x701a,&report.post_iq)||
       !read_f(0x7019,&report.post_pos)||!healthy()||fabsf(report.post_iq)>.18f){quit(67);return;}
#ifdef R8_POSITION
    report.trace[report.timer-1]=report.post_pos-report.p0;
    if(fabsf(report.post_pos-goal)>.025f){quit(72);return;}
#endif
    if(phase==COAST){
        if(now-started>MAX_MS+1800u){quit(68);return;}
        if(fabsf(report.post_speed)<.20f){
            if(!rest_at)rest_at=now;
            if(now-rest_at>=100u)phase=REST;
        }else rest_at=0;
        return;
    }
    if(fabsf(report.post_speed)>.35f){quit(69);return;}
    if(now-rest_at>=2000u)phase=(report.timer==8)?IDLE:BEGIN;
}
