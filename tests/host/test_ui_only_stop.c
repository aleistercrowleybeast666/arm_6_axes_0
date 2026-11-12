#include "business_mock.h"
#include "hmi_gui.h"
#include <assert.h>
#include <stdio.h>
static void snapshot(AppSnapshot *a, OperationManager *o, RobotControl *r) {
    a->robot=r->machine.state;a->startup=o->startup.state;a->operation=o->snapshot;
}
int main(void) {
    BusinessMock_Reset();CommandManager_Init();StorageService_Init();
    RobotControl r;assert(RobotControl_Init(&r)==ARM_OK);
    OperationManager o;OperationManager_Init(&o,0);
    HmiGui g;HmiGui_Init(&g);g.developer_secure_channel=true;
    LocalUi u;LocalUi_Init(&u);StorageSnapshot s={0};AppSnapshot a={0};AppCommand cmd;
    snapshot(&a,&o,&r);
    assert(!HmiGui_Handle(&g,&u,HMI_DEV_ENTER,&a,&s,&cmd));assert(g.developer.active);
    assert(HmiGui_Handle(&g,&u,HMI_KEY_SOFT_STOP,&a,&s,&cmd));
    assert(OperationManager_Command(&o,&r,&cmd,10)==ARM_OK);
    OperationManager_Step(&o,&r,11);snapshot(&a,&o,&r);
    HmiGui_Sync(&g,&u,&a,&s);
    assert(r.machine.state==ROBOT_DISABLED && o.startup.state==STARTUP_UI_ONLY);
    assert(!g.stop_pending);
    assert(!HmiGui_Handle(&g,&u,HMI_DEV_ENTER,&a,&s,&cmd));assert(g.developer.active);
    /* Link-loss path: GUI reset and the same App_RequestSoftStop consumer. */
    HmiGui_ResetLink(&g,&u);OperationManager_SoftStop(&o,&r,20);
    OperationManager_Step(&o,&r,21);snapshot(&a,&o,&r);
    assert(!HmiGui_Handle(&g,&u,HMI_DEV_ENTER,&a,&s,&cmd));assert(g.developer.active);
    AppCommand move={.source=CONTROL_SOURCE_LOCAL,.type=CMD_GO_HOME};
    assert(OperationManager_Command(&o,&r,&move,30)==ARM_NOT_READY);
    assert(r.machine.state==ROBOT_DISABLED);
    /* Pending commands are cleared and not replayed after reconnect. */
    assert(CommandManager_Submit(&move)==ARM_OK);
    OperationManager_SoftStop(&o,&r,40);assert(!CommandManager_Take(&cmd));
    puts("UI-only STOP/link-loss recovery: PASS");return 0;
}
