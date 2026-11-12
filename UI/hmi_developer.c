#include "hmi_developer.h"
#include <math.h>
#include <string.h>
static void load_axis(HmiDeveloper *dev)
{
    const HmiDeveloperGains *g = &dev->ram[dev->axis];
    dev->kp = g->valid ? g->kp : 0U;
    dev->kd_tenths = g->valid ? g->kd_tenths : 0U;
    dev->dirty = false;
}
void HmiDeveloper_Init(HmiDeveloper *dev)
{
    if (dev != NULL) { memset(dev, 0, sizeof(*dev)); dev->last_result = ARM_OK; }
}
void HmiDeveloper_Invalidate(HmiDeveloper *dev)
{
    if (dev == NULL) return;
    dev->active = false;
    if (dev->axis >= AXIS_COUNT) dev->axis = 0U;
    load_axis(dev);
}
bool HmiDeveloper_IsAction(uint16_t action)
{ return action >= HMI_DEV_ENTER && action <= HMI_DEV_DISCARD; }
bool HmiDeveloper_ValidGains(float kp, float kd)
{
    return isfinite(kp) && isfinite(kd) && kp >= 0.0f && kp <= (float)HMI_DEV_KP_MAX &&
           kd >= 0.0f && kd <= (float)HMI_DEV_KD_TENTHS_MAX / 10.0f;
}
ArmResult HmiDeveloper_Handle(HmiDeveloper *dev, uint16_t action, bool disabled, bool idle)
{
    ArmResult result = ARM_OK;
    if (dev == NULL) return ARM_INVALID_ARGUMENT;
    if (!HmiDeveloper_IsAction(action)) result = ARM_INVALID_ARGUMENT;
    else if (action == HMI_DEV_EXIT) HmiDeveloper_Invalidate(dev);
    else if (!disabled || !idle) { HmiDeveloper_Invalidate(dev); result = ARM_NOT_READY; }
    else if (action == HMI_DEV_ENTER) { HmiDeveloper_Invalidate(dev); dev->active = true; }
    else if (!dev->active || dev->axis >= AXIS_COUNT) result = ARM_NOT_READY;
    else {
        switch (action) {
        case HMI_DEV_AXIS_PREV:
            dev->axis = (uint16_t)((dev->axis + AXIS_COUNT - 1U) % AXIS_COUNT); load_axis(dev); break;
        case HMI_DEV_AXIS_NEXT:
            dev->axis = (uint16_t)((dev->axis + 1U) % AXIS_COUNT); load_axis(dev); break;
        case HMI_DEV_KP_UP:
            if (dev->kp >= HMI_DEV_KP_MAX) result = ARM_OUT_OF_LIMIT;
            else { ++dev->kp; dev->dirty = true; } break;
        case HMI_DEV_KP_DOWN:
            if (dev->kp == 0U) result = ARM_OUT_OF_LIMIT;
            else { --dev->kp; dev->dirty = true; } break;
        case HMI_DEV_KD_UP:
            if (dev->kd_tenths >= HMI_DEV_KD_TENTHS_MAX) result = ARM_OUT_OF_LIMIT;
            else { ++dev->kd_tenths; dev->dirty = true; } break;
        case HMI_DEV_KD_DOWN:
            if (dev->kd_tenths == 0U) result = ARM_OUT_OF_LIMIT;
            else { --dev->kd_tenths; dev->dirty = true; } break;
        case HMI_DEV_APPLY_RAM:
            if (dev->kp > HMI_DEV_KP_MAX || dev->kd_tenths > HMI_DEV_KD_TENTHS_MAX)
                result = ARM_OUT_OF_LIMIT;
            else if (dev->revision == UINT32_MAX) result = ARM_NOT_READY;
            else { dev->ram[dev->axis] = (HmiDeveloperGains){dev->kp, dev->kd_tenths, true};
                   ++dev->revision; dev->dirty = false; } break;
        case HMI_DEV_DISCARD: load_axis(dev); break;
        default: result = ARM_INVALID_ARGUMENT; break;
        }
    }
    dev->last_result = result;
    return result;
}
