#include "cascade_pid.h"
#include <assert.h>
#include <float.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static void near(float a,float b) { assert(fabsf(a-b)<0.0001f); }
static float step(CascadePid *p,CascadePidGains g,float s,float m,float limit)
{
    float out=999;
    assert(CascadePid_Step(p,&g,s,m,0.01f,limit,10,0,&out));
    return out;
}
int main(void)
{
    CascadePid p; CascadePid_Reset(&p);
    CascadePidGains g={2,0,0};
    near(step(&p,g,2,1,10),2);
    CascadePid_Reset(&p); g=(CascadePidGains){0,2,0};
    near(step(&p,g,1,0,10),0.02f);
    near(step(&p,g,1,0,10),0.04f);
    CascadePid_Reset(&p); g=(CascadePidGains){0,0,0.1f};
    near(step(&p,g,0,0,100),0);
    near(step(&p,g,100,0,100),0); /* target jump: no derivative kick */
    near(step(&p,g,100,1,100),-10);
    CascadePid_Reset(&p);
    float out;
    assert(CascadePid_Step(&p,&g,0,0,0.01f,100,10,0.09f,&out));
    assert(CascadePid_Step(&p,&g,0,1,0.01f,100,10,0.09f,&out));
    near(out,-1); /* filtered rather than unfiltered -10 */

    CascadePid_Reset(&p); g=(CascadePidGains){2,1,0};
    for(int i=0;i<1000;i++) near(step(&p,g,10,0,1),1);
    near(p.integral,0); /* saturated P cannot wind up I */
    g=(CascadePidGains){0,1,0};
    for(int i=0;i<50;i++) step(&p,g,1,0,1);
    near(p.integral,0.5f);
    g.kp=10;
    for(int i=0;i<10;i++) step(&p,g,-1,0,1);
    /* Negative saturation freezes negative integration, including with +I. */
    near(p.integral,0.5f);
    g.kp=0;
    for(int i=0;i<50;i++) step(&p,g,-1,0,1);
    near(p.integral,0);
    p.integral=2;
    step(&p,g,-1,0,1); /* out still +saturated, opposite error must unwind */
    near(p.integral,1.99f);

    CascadePid snapshot=p; out=123;
    float bad_dt[]={0,-0.01f,0.031f,NAN,INFINITY};
    for(unsigned i=0;i<sizeof(bad_dt)/sizeof(bad_dt[0]);i++) {
        assert(!CascadePid_Step(&p,&g,1,0,bad_dt[i],1,1,0,&out));
        assert(memcmp(&p,&snapshot,sizeof(p))==0); near(out,123);
    }
    assert(!CascadePid_Step(&p,&g,NAN,0,0.01f,1,1,0,&out));
    assert(!CascadePid_Step(&p,&g,0,INFINITY,0.01f,1,1,0,&out));
    assert(!CascadePid_Step(&p,&g,0,0,0.01f,0,1,0,&out));
    assert(!CascadePid_Step(&p,&g,0,0,0.01f,1,-1,0,&out));
    assert(!CascadePid_Step(&p,&g,0,0,0.01f,1,1,-1,&out));
    g.kp=INFINITY; assert(!CascadePid_ValidGains(&g));
    g.kp=-1; assert(!CascadePid_ValidGains(&g));
    g.kp=FLT_MAX;
    assert(!CascadePid_Step(&p,&g,FLT_MAX,-FLT_MAX,0.01f,1,1,0,&out));
    assert(memcmp(&p,&snapshot,sizeof(p))==0); near(out,123);

    /* Toy damped unit-inertia plant, NOT measured robot tuning or validation. */
    CascadePid pos,vel; CascadePid_Reset(&pos); CascadePid_Reset(&vel);
    CascadePidGains pg={2,0.05f,0.1f},vg={4,0.5f,0.05f};
    float x=0,v=0,speed,torque;
    for(int i=0;i<4000;i++) {
        assert(CascadePid_Step(&pos,&pg,1,x,0.005f,2,0.1f,0.02f,&speed));
        assert(CascadePid_Step(&vel,&vg,speed,v,0.005f,3,0.5f,0.02f,&torque));
        v+=(torque-0.5f*v)*0.005f; x+=v*0.005f;
        assert(isfinite(x)&&isfinite(v)&&fabsf(x)<2&&fabsf(v)<3);
    }
    assert(fabsf(x-1)<0.05f&&fabsf(v)<0.05f);
    puts("cascade_pid: PASS (software tests only; no hardware tuning claim)");
    return 0;
}
