#include "consumer_device.h"
#include <string.h>

static bool ConsumerDevice_HasMotion(const ConsumerDevice *device)
{
    const ConsumerDeviceConfig *config = &device->config;
    return config->read_inputs && config->start_action && config->stop_action &&
           config->model_id && config->calibration_revision;
}

static bool ConsumerDevice_HasUpdate(const ConsumerDevice *device)
{
    const ConsumerDeviceConfig *config = &device->config;
    return config->read_inputs && config->queue_update &&
           config->update_target_id && config->update_max_bytes;
}

bool ConsumerDevice_OwnsHardware(const ConsumerDevice *device)
{
    return device && (device->motion_uncertain || device->state == CONSUMER_STATE_RUNNING ||
                      device->state == CONSUMER_STATE_STOPPING ||
                      device->update_request_id != 0U || device->state == CONSUMER_STATE_UPDATE_PENDING);
}

static bool ConsumerDevice_SafeIdle(const ConsumerDevice *device)
{
    return device->link_live && device->inputs.healthy && device->inputs.exclusive &&
           device->inputs.stopped_and_disabled;
}

static bool ConsumerDevice_CanClaim(const ConsumerDevice *device)
{
    return ConsumerDevice_SafeIdle(device) && device->state != CONSUMER_STATE_FAULT &&
           !ConsumerDevice_OwnsHardware(device);
}

static bool ConsumerDevice_CanStart(const ConsumerDevice *device)
{
    return ConsumerDevice_CanClaim(device) && device->inputs.motion_permit &&
           ConsumerDevice_HasMotion(device);
}

static bool ConsumerDevice_UpdateIsSafe(const ConsumerDevice *device)
{
    return ConsumerDevice_SafeIdle(device) && device->inputs.update_power_safe &&
           !device->inputs.motion_permit;
}

static bool ConsumerDevice_CanUpdate(const ConsumerDevice *device)
{
    return ConsumerDevice_CanClaim(device) && ConsumerDevice_UpdateIsSafe(device) &&
           ConsumerDevice_HasUpdate(device);
}

static void ConsumerDevice_RefreshInputs(ConsumerDevice *device)
{
    ConsumerDeviceInputs inputs = {0};
    if (!device->config.read_inputs ||
        !device->config.read_inputs(device->config.context, &inputs))
        inputs = (ConsumerDeviceInputs){0};
    device->inputs = inputs;
}

static void ConsumerDevice_BeginStop(ConsumerDevice *device, ConsumerDeviceState outcome,
                                     uint32_t now_ms)
{
    device->state = CONSUMER_STATE_STOPPING;
    device->stop_result = outcome;
    device->stop_tick = now_ms;
    device->config.stop_action(device->config.context, device->action_request_id);
}

static bool ConsumerDevice_HasCurrentReport(const ConsumerDevice *device)
{
    return device->action_request_id != 0U &&
           device->inputs.operation_id == device->action_request_id;
}

static bool ConsumerDevice_HasTerminalReport(const ConsumerDevice *device)
{
    return ConsumerDevice_HasCurrentReport(device) &&
           (device->inputs.motion == CONSUMER_MOTION_SUCCEEDED ||
            device->inputs.motion == CONSUMER_MOTION_CANCELLED ||
            device->inputs.motion == CONSUMER_MOTION_FAULT);
}

static void ConsumerDevice_CheckMotion(ConsumerDevice *device, uint32_t now_ms)
{
    if (!device->inputs.healthy || !device->inputs.exclusive)
        ConsumerDevice_BeginStop(device, CONSUMER_STATE_FAULT, now_ms);
    else if (!device->link_live || !device->inputs.motion_permit)
        ConsumerDevice_BeginStop(device, CONSUMER_STATE_CANCELLED, now_ms);
    else if (ConsumerDevice_HasTerminalReport(device))
    {
        ConsumerDeviceState outcome = CONSUMER_STATE_FAULT;
        if (device->inputs.motion == CONSUMER_MOTION_SUCCEEDED)
            outcome = CONSUMER_STATE_COMPLETED;
        else if (device->inputs.motion == CONSUMER_MOTION_CANCELLED)
            outcome = CONSUMER_STATE_CANCELLED;
        if (device->inputs.stopped_and_disabled)
            device->state = outcome;
        else
            ConsumerDevice_BeginStop(device, outcome, now_ms);
    }
    else if (ConsumerDevice_HasCurrentReport(device) && device->inputs.motion == CONSUMER_MOTION_RUNNING)
        device->report_tick = now_ms;
    else if ((uint32_t)(now_ms - device->report_tick) >= CONSUMER_DEVICE_REPORT_TIMEOUT_MS)
        ConsumerDevice_BeginStop(device, CONSUMER_STATE_FAULT, now_ms);
}

static void ConsumerDevice_CheckStop(ConsumerDevice *device, uint32_t now_ms)
{
    if (ConsumerDevice_HasTerminalReport(device) && device->inputs.stopped_and_disabled)
    {
        device->state = device->inputs.motion == CONSUMER_MOTION_FAULT ? CONSUMER_STATE_FAULT :
                                                                        device->stop_result;
    }
    else if ((uint32_t)(now_ms - device->stop_tick) >= CONSUMER_DEVICE_STOP_TIMEOUT_MS)
    {
        device->motion_uncertain = true;
        device->state = CONSUMER_STATE_FAULT;
    }
}

void ConsumerDevice_Init(ConsumerDevice *device, const ConsumerDeviceConfig *config,
                         uint64_t boot_session)
{
    if (!device)
        return;
    memset(device, 0, sizeof(*device));
    if (config)
        device->config = *config;
    device->boot_session = boot_session;
}

void ConsumerDevice_Step(ConsumerDevice *device, uint32_t now_ms)
{
    if (!device)
        return;
    if (device->link_live && (uint32_t)(now_ms - device->heartbeat_tick) >= CONSUMER_DEVICE_LEASE_MS)
        device->link_live = false;
    ConsumerDevice_RefreshInputs(device);
    if (device->state == CONSUMER_STATE_RUNNING)
        ConsumerDevice_CheckMotion(device, now_ms);
    else if (device->state == CONSUMER_STATE_STOPPING)
        ConsumerDevice_CheckStop(device, now_ms);
    else if (device->state == CONSUMER_STATE_UPDATE_PENDING && !ConsumerDevice_UpdateIsSafe(device))
        device->state = CONSUMER_STATE_FAULT;
    else if (device->state == CONSUMER_STATE_LOCKED || device->state == CONSUMER_STATE_READY)
        device->state = ConsumerDevice_CanStart(device) ? CONSUMER_STATE_READY : CONSUMER_STATE_LOCKED;
}

void ConsumerDevice_GetStatus(const ConsumerDevice *device, ConsumerDeviceStatus *status)
{
    if (!device || !status)
        return;
    *status = (ConsumerDeviceStatus){
        .state = device->state,
        .flags = (uint8_t)((ConsumerDevice_CanStart(device) ? CONSUMER_FLAG_CAN_START : 0U) |
                          (device->inputs.motion_permit ? CONSUMER_FLAG_LOCAL_PERMIT : 0U) |
                          (device->link_live ? CONSUMER_FLAG_LINK_LIVE : 0U) |
                          (device->inputs.stopped_and_disabled && !device->motion_uncertain &&
                           device->state != CONSUMER_STATE_RUNNING && device->state != CONSUMER_STATE_STOPPING ?
                               CONSUMER_FLAG_STOPPED : 0U) |
                          (ConsumerDevice_CanUpdate(device) ? CONSUMER_FLAG_CAN_PREPARE_UPDATE : 0U) |
                          (ConsumerDevice_HasMotion(device) ? CONSUMER_FLAG_MOTION_CONFIGURED : 0U) |
                          (ConsumerDevice_HasUpdate(device) ? CONSUMER_FLAG_UPDATE_CONFIGURED : 0U)),
        .boot_session = device->boot_session,
        .link_epoch = device->link_live ? device->link_epoch : 0U,
        .action_request_id = device->action_request_id,
        .model_id = device->config.model_id,
        .calibration_revision = device->config.calibration_revision,
        .update_request_id = device->update_request_id
    };
}

void ConsumerDevice_LocalStop(ConsumerDevice *device, uint32_t now_ms)
{
    if (!device)
        return;
    device->link_live = false;
    if (device->state == CONSUMER_STATE_RUNNING)
        ConsumerDevice_BeginStop(device, CONSUMER_STATE_CANCELLED, now_ms);
    if (device->state == CONSUMER_STATE_READY)
        device->state = CONSUMER_STATE_LOCKED;
    else if (device->state == CONSUMER_STATE_UPDATE_PENDING)
        device->state = CONSUMER_STATE_FAULT;
}

bool ConsumerDevice_UpdateHandoffAllowed(ConsumerDevice *device, uint32_t request_id,
                                         uint32_t now_ms)
{
    if (!device || !request_id)
        return false;
    ConsumerDevice_Step(device, now_ms);
    return device->state == CONSUMER_STATE_UPDATE_PENDING &&
           device->update_request_id == request_id;
}

void ConsumerDevice_UpdateFailed(ConsumerDevice *device, uint32_t request_id)
{
    if (device && device->state == CONSUMER_STATE_UPDATE_PENDING && request_id &&
        device->update_request_id == request_id)
        device->state = CONSUMER_STATE_FAULT;
}

ConsumerDeviceResult ConsumerDevice_Heartbeat(ConsumerDevice *device, uint32_t now_ms)
{
    if (!device)
        return CONSUMER_DEVICE_BAD_ARGUMENT;
    if (!device->boot_session)
        return CONSUMER_DEVICE_LOCKED;
    ConsumerDevice_Step(device, now_ms);
    if (!device->link_live)
    {
        if (device->link_epoch == UINT32_MAX)
            return CONSUMER_DEVICE_LOCKED;
        ++device->link_epoch;
        device->link_live = true;
    }
    device->heartbeat_tick = now_ms;
    if (device->state == CONSUMER_STATE_LOCKED && ConsumerDevice_CanStart(device))
        device->state = CONSUMER_STATE_READY;
    return CONSUMER_DEVICE_OK;
}

static bool ConsumerDevice_HasLease(const ConsumerDevice *device, uint32_t link_epoch)
{
    return device->link_live && link_epoch == device->link_epoch;
}

static ConsumerDeviceResult ConsumerDevice_ClaimRequest(ConsumerDevice *device, uint32_t link_epoch,
                                                        uint32_t request_id, uint32_t now_ms)
{
    ConsumerDevice_Step(device, now_ms);
    if (!ConsumerDevice_HasLease(device, link_epoch))
        return CONSUMER_DEVICE_NO_LEASE;
    if (!request_id)
        return CONSUMER_DEVICE_BAD_ARGUMENT;
    if (request_id <= device->highest_request_id)
        return CONSUMER_DEVICE_REPLAY;
    device->highest_request_id = request_id;
    if (ConsumerDevice_OwnsHardware(device))
        return CONSUMER_DEVICE_BUSY;
    return CONSUMER_DEVICE_OK;
}

ConsumerDeviceResult ConsumerDevice_StartAction(ConsumerDevice *device, uint32_t link_epoch,
                                                const ConsumerDeviceAction *action, uint32_t now_ms)
{
    if (!device || !action || !action->action_key)
        return CONSUMER_DEVICE_BAD_ARGUMENT;
    ConsumerDeviceResult result = ConsumerDevice_ClaimRequest(device, link_epoch, action->request_id, now_ms);
    if (result != CONSUMER_DEVICE_OK)
        return result;
    if (!ConsumerDevice_CanStart(device))
        return CONSUMER_DEVICE_LOCKED;
    if (action->model_id != device->config.model_id ||
        action->calibration_revision != device->config.calibration_revision)
        return CONSUMER_DEVICE_MODEL_MISMATCH;
    device->action_request_id = action->request_id;
    device->report_tick = now_ms;
    device->state = CONSUMER_STATE_RUNNING;
    if (!device->config.start_action(device->config.context, action))
    {
        ConsumerDevice_BeginStop(device, CONSUMER_STATE_FAULT, now_ms);
        return CONSUMER_DEVICE_BACKEND_ERROR;
    }
    return CONSUMER_DEVICE_OK;
}

ConsumerDeviceResult ConsumerDevice_CancelAction(ConsumerDevice *device, uint32_t link_epoch,
                                                 uint32_t operation_id, uint32_t now_ms)
{
    if (!device || !operation_id)
        return CONSUMER_DEVICE_BAD_ARGUMENT;
    ConsumerDevice_Step(device, now_ms);
    if (!ConsumerDevice_HasLease(device, link_epoch))
        return CONSUMER_DEVICE_NO_LEASE;
    if (operation_id != device->action_request_id)
        return CONSUMER_DEVICE_BAD_ARGUMENT;
    if (device->state == CONSUMER_STATE_RUNNING)
        ConsumerDevice_BeginStop(device, CONSUMER_STATE_CANCELLED, now_ms);
    return CONSUMER_DEVICE_OK;
}

ConsumerDeviceResult ConsumerDevice_PrepareUpdate(ConsumerDevice *device, uint32_t link_epoch,
                                                   const ConsumerDeviceUpdate *update, uint32_t now_ms)
{
    if (!device || !update || !update->staging_id || !update->image_bytes)
        return CONSUMER_DEVICE_BAD_ARGUMENT;
    ConsumerDeviceResult result = ConsumerDevice_ClaimRequest(device, link_epoch, update->request_id, now_ms);
    if (result != CONSUMER_DEVICE_OK)
        return result;
    if (!ConsumerDevice_CanUpdate(device))
        return CONSUMER_DEVICE_LOCKED;
    if (update->target_id != device->config.update_target_id ||
        update->image_bytes > device->config.update_max_bytes ||
        update->version <= device->config.installed_version)
        return CONSUMER_DEVICE_BAD_ARGUMENT;
    ConsumerDeviceState previous = device->state;
    device->state = CONSUMER_STATE_UPDATE_PENDING;
    if (!device->config.queue_update(device->config.context, update))
    {
        device->state = previous;
        return CONSUMER_DEVICE_BACKEND_ERROR;
    }
    device->update_request_id = update->request_id;
    return CONSUMER_DEVICE_OK;
}
