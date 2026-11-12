#include "startup_manager.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    StartupManager s;
    RobotControl c = {0};
    c.machine.state = ROBOT_DISABLED;
    StartupManager_Init(&s, STARTUP_POSITION_ASSUME_STOW, 0);
    assert(s.state == STARTUP_UI_ONLY);
    assert(StartupManager_Step(NULL, &c, 1) == ARM_INVALID_ARGUMENT);
    assert(StartupManager_Step(&s, NULL, 1) == ARM_INVALID_ARGUMENT);
    for (unsigned n=0; n<4; n++) {
        assert(StartupManager_Step(&s, &c, n*20000U) == ARM_OUTPUT_DISABLED);
        assert(s.state == STARTUP_UI_ONLY);
        assert(c.machine.state == ROBOT_DISABLED);
        assert(!c.enable_pending && !c.startup_escape);
    }
    s.state = STARTUP_READY; /* No stale/corrupted startup flag may enable this branch. */
    assert(StartupManager_Step(&s, &c, UINT32_MAX) == ARM_OUTPUT_DISABLED);
    assert(s.state == STARTUP_UI_ONLY);
    puts("UI-only startup: PASS");
    return 0;
}
