#ifndef PATH_EXECUTION_CLI_H
#define PATH_EXECUTION_CLI_H
#include "six_axis_path.h"
#include "operation_manager.h"
typedef struct {SixAxisPathIo motor;ArmResult(*begin)(const uint8_t[6],uint8_t);void(*end)(void);bool(*available)(void);} PathExecutionIo;
typedef struct {bool configured,active,session,stop_confirmed;ArmResult result;TrackResult load_result;OperationSnapshot operation;} PathExecutionSnapshot;
void PathExecution_Snapshot(PathExecutionSnapshot*);
bool PathExecution_Command(const AppCommand*,uint32_t,ArmResult*);
void PathExecution_Init(PathExecutionIo);
bool PathExecution_Execute(const char*,uint32_t,char*,size_t);
void PathExecution_Step(uint32_t,bool);
void PathExecution_Receive(const CanFrame*);
void PathExecution_Stop(uint32_t);
bool PathExecution_Busy(void);
#endif
