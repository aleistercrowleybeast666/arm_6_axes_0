#ifndef ARM_TRACK_CLI_H
#define ARM_TRACK_CLI_H
#include "storage_service.h"
void TrackCli_Init(void);
bool TrackCli_Execute(const char*,uint32_t,char*,size_t);
bool TrackCli_Poll(uint32_t,char*,size_t);
void TrackCli_Abort(void); /* Only cancels uncommitted RAM upload, never claims disk rollback. */
#endif
