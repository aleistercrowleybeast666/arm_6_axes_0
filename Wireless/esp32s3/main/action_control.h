#ifndef __ACTION_CONTROL_H
#define __ACTION_CONTROL_H
#include "board_link.h"
#include "transfer.h"

#define CONTROL_TICKET_HEX 32U

typedef enum {
    CONTROL_OK, CONTROL_INVALID, CONTROL_BUSY, CONTROL_MISSING, CONTROL_CONFLICT,
    CONTROL_LOCKED, CONTROL_LINK_LOST, CONTROL_STORAGE_ERROR, CONTROL_STALE_TICKET,
    CONTROL_START_POSE, CONTROL_LIMIT
} ActionControlResult;

typedef enum { CONTROL_PLAY, CONTROL_TEACH } ActionControlKind;
typedef enum {
    CONTROL_ACCEPTED, CONTROL_RUNNING, CONTROL_COMPLETED, CONTROL_STOPPED, CONTROL_FAULT,
    CONTROL_RECORDING, CONTROL_FROZEN, CONTROL_SAVED, CONTROL_CANCELLED
} ActionControlState;

typedef struct {
    ActionControlKind kind;
    ActionControlState state;
    char id[TRANSFER_ID_MAX + 1], action[TRANSFER_ID_MAX + 1], name[TRANSFER_NAME_MAX + 1];
    uint32_t boot, owner, samples;
    bool stop_confirmed;
} ActionControlEntry;

ActionControlResult ActionControl_Init(void);
bool ActionControl_IsReserved(const char *action_id);
const char *ActionControl_GetTicket(void);
ActionControlResult ActionControl_GetEntry(ActionControlKind kind, const char *id, ActionControlEntry *out);
ActionControlResult ActionControl_Start(ActionControlKind kind, const char *id, const char *action_or_name,
                                      const char *ticket, ActionControlEntry *out);
ActionControlResult ActionControl_Stop(ActionControlKind kind, const char *id, ActionControlEntry *out);
ActionControlResult ActionControl_SaveTeach(const char *id, ActionControlEntry *out);
#endif
