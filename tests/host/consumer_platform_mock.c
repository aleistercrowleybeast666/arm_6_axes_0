#include "platform_lock.h"

/* Host consumers run serially; no interrupts or concurrent producers. */
void Platform_EnterCritical(void) {}
void Platform_ExitCritical(void) {}
