#ifndef PID_CLI_H
#define PID_CLI_H
#include "current_pid_trial.h"
typedef struct {CurrentPidTrialIo motor;ArmResult(*begin)(uint8_t,uint8_t);void(*end)(void);uint32_t seed;} PidCliIo;
void PidCli_Init(PidCliIo);
bool PidCli_Execute(const char*,uint32_t,char*,size_t);
void PidCli_Step(uint32_t,bool);
void PidCli_Receive(const CanFrame*);
void PidCli_Stop(uint32_t);
bool PidCli_Poll(uint32_t,char*,size_t);
/* All APIs serialize through Platform critical sections. Screen callers must first
 * authenticate the published HMI action and actual page/session; these keys are
 * stale-view/owner guards, not substitutes for HMI authentication. ScreenClose
 * is required on real page exit or link timeout, with the original generation.
 * Snapshot feedback is live, but revision only tracks authorization/state changes.
 * Gains are fixed-point millionths. CLI config is RAM-only; prepare sends STOP.
 */
typedef enum { PID_OWNER_NONE, PID_OWNER_CLI, PID_OWNER_SCREEN } PidCliOwner;
typedef struct { uint32_t revision,session,nonce,gui_session[4],generation; } PidCliScreenKey;
typedef struct { CurrentPidTrial trial; CurrentPidTrialConfig config; uint32_t gains_u[6],revision; bool config_ready; PidCliOwner owner; } PidCliSnapshot;
void PidCli_Snapshot(PidCliSnapshot*);
ArmResult PidCli_ScreenRequest(uint16_t action,const PidCliScreenKey*,int32_t target_mrad,bool velocity_mode,uint32_t duration_ms,uint32_t travel_mrad,uint32_t now);
ArmResult PidCli_ScreenSetGains(const PidCliScreenKey*,const uint32_t gains_u[6],uint32_t now);
void PidCli_ScreenClose(const uint32_t gui_session[4],uint32_t generation,uint32_t now);
#endif
