#ifndef SIX_AXIS_PATH_H
#define SIX_AXIS_PATH_H
#include "cybergear_protocol.h"
#include "track_player.h"
#define SAP_FEEDBACK_MS 100U
#define SAP_PARAM_MS 250U
#define SAP_PREPARE_MS 5000U
#define SAP_STOP_MS 500U
#define SAP_SETTLE_MS 1000U
/* Mode1 uses the motor's position controller, NOT the MCU's full dual PID.
 * current_limit is a verified motor parameter, not a certified protection. */
typedef struct {
 uint8_t motor_id; CyberGearProfile profile; int8_t sign;
 float zero_rad,lower_rad,upper_rad,max_speed_rad_s,max_accel_rad_s2,current_limit_a;
 bool commissioned;
} SixAxisPathAxisConfig;
typedef struct {
 uint8_t host_id; SixAxisPathAxisConfig axis[AXIS_COUNT];
 float start_tolerance_rad,following_error_rad,max_temperature_c;
 uint32_t model_id; bool commissioned;
} SixAxisPathConfig;
typedef struct {ArmResult(*arm)(void*);ArmResult(*send)(void*,const CanFrame*,size_t);void(*revoke)(void*);void*context;bool permitted;} SixAxisPathIo;
typedef enum {SAP_IDLE,SAP_PREPARING,SAP_ENABLING,SAP_VERIFYING,SAP_RUNNING,SAP_SETTLING,SAP_STOPPING,SAP_DONE,SAP_FAULT} SixAxisPathMode;
typedef struct {
 SixAxisPathIo io;SixAxisPathConfig config;SixAxisPathMode mode,stop_from;ArmResult result,stop_reason;
 const TrackSample *samples;TrackHeader header;RobotTrajectorySample target;
 CyberGearState feedback[AXIS_COUNT];uint32_t seq[AXIS_COUNT],boundary_seq[AXIS_COUNT];
 uint32_t start_ms,phase_ms,param_ms,last_step_ms,last_refresh_ms,run_ms,last_tx_ms;
 uint8_t setup_axis,setup_param;bool configured,pending,param_ok,stop_confirmed,fault_latched;
 float initial_motor_rad[AXIS_COUNT];
} SixAxisPath;
void SixAxisPath_Init(SixAxisPath*,SixAxisPathIo);
bool SixAxisPath_ValidConfig(const SixAxisPathConfig*);
ArmResult SixAxisPath_Configure(SixAxisPath*,const SixAxisPathConfig*);
bool SixAxisPath_Active(const SixAxisPath*);
/* Caller owns immutable samples until DONE/FAULT. No TrackBuffer ownership changes here.
 * Start explicitly requests motion after preflight; never invoked at boot.
 * No assumptions about mechanical zero or future gearbox collision hardware. */
ArmResult SixAxisPath_Start(SixAxisPath*,const TrackSample*,const TrackHeader*,uint32_t now,bool exclusive);
ArmResult SixAxisPath_Receive(SixAxisPath*,const CanFrame*);
void SixAxisPath_Step(SixAxisPath*,uint32_t now,bool exclusive);
void SixAxisPath_Stop(SixAxisPath*,ArmResult reason,uint32_t now);
#endif
