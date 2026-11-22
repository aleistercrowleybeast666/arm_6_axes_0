#include "consumer_link.h"
#include "track_format.h"
#include <assert.h>
#include <string.h>

#define TEST_SESSION UINT64_C(0x123456789ABCDEF0)
#define TEST_MODEL 0x10293847U
#define TEST_CALIBRATION 7U

typedef struct
{
    ConsumerDeviceInputs inputs;
    ConsumerDeviceAction action;
    ConsumerDeviceUpdate update;
    unsigned starts, stops, updates;
    bool allow_start, allow_update;
} TestBackend;

static bool Test_ReadInputs(void *context, ConsumerDeviceInputs *inputs)
{
    const TestBackend *backend = context;
    *inputs = backend->inputs;
    return true;
}

static bool Test_Start(void *context, const ConsumerDeviceAction *action)
{
    TestBackend *backend = context;
    ++backend->starts;
    backend->action = *action;
    backend->inputs.operation_id = action->request_id;
    backend->inputs.motion = CONSUMER_MOTION_RUNNING;
    backend->inputs.stopped_and_disabled = false;
    return backend->allow_start;
}

static void Test_Stop(void *context, uint32_t operation_id)
{
    TestBackend *backend = context;
    assert(operation_id == backend->action.request_id);
    ++backend->stops;
}

static bool Test_QueueUpdate(void *context, const ConsumerDeviceUpdate *update)
{
    TestBackend *backend = context;
    ++backend->updates;
    backend->update = *update;
    return backend->allow_update;
}

static void Test_Init(ConsumerDevice *device, TestBackend *backend)
{
    *backend = (TestBackend){
        .inputs = {.motion_permit = true, .healthy = true, .exclusive = true,
                   .stopped_and_disabled = true, .update_power_safe = true},
        .allow_start = true,
        .allow_update = true
    };
    const ConsumerDeviceConfig config = {
        .read_inputs = Test_ReadInputs,
        .start_action = Test_Start,
        .stop_action = Test_Stop,
        .queue_update = Test_QueueUpdate,
        .context = backend,
        .model_id = TEST_MODEL,
        .calibration_revision = TEST_CALIBRATION,
        .update_target_id = CONSUMER_DEVICE_STM32_TARGET,
        .update_max_bytes = 1024,
        .installed_version = 2
    };
    ConsumerDevice_Init(device, &config, TEST_SESSION);
}

static ConsumerDeviceStatus Test_Status(const ConsumerDevice *device)
{
    ConsumerDeviceStatus status;
    ConsumerDevice_GetStatus(device, &status);
    return status;
}

static ConsumerDeviceAction Test_Action(uint32_t id)
{
    return (ConsumerDeviceAction){
        .request_id = id, .action_key = 60, .model_id = TEST_MODEL,
        .calibration_revision = TEST_CALIBRATION, .action_crc32 = 0x98765432
    };
}

static ConsumerDeviceUpdate Test_Update(uint32_t id)
{
    return (ConsumerDeviceUpdate){
        .request_id = id, .staging_id = 31, .target_id = CONSUMER_DEVICE_STM32_TARGET,
        .image_bytes = 128, .version = 3
    };
}

static void Test_RemoteAction(void)
{
    ConsumerDevice device;
    TestBackend backend;
    Test_Init(&device, &backend);
    ConsumerDeviceAction action = Test_Action(1);
    assert(ConsumerDevice_StartAction(&device, 1, &action, 0) == CONSUMER_DEVICE_NO_LEASE);
    assert(ConsumerDevice_Heartbeat(&device, 1) == CONSUMER_DEVICE_OK);
    assert(Test_Status(&device).state == CONSUMER_STATE_READY);
    assert(Test_Status(&device).flags & CONSUMER_FLAG_CAN_START);
    action.model_id = TEST_MODEL + 1;
    assert(ConsumerDevice_StartAction(&device, 1, &action, 2) == CONSUMER_DEVICE_MODEL_MISMATCH);
    assert(backend.starts == 0);
    action = Test_Action(1);
    assert(ConsumerDevice_StartAction(&device, 1, &action, 3) == CONSUMER_DEVICE_REPLAY);
    action = Test_Action(2);
    assert(ConsumerDevice_StartAction(&device, 1, &action, 4) == CONSUMER_DEVICE_OK);
    assert(backend.starts == 1 && backend.action.action_crc32 == action.action_crc32);
    assert(Test_Status(&device).state == CONSUMER_STATE_RUNNING);
    assert(!(Test_Status(&device).flags & CONSUMER_FLAG_STOPPED));
    assert(ConsumerDevice_StartAction(&device, 1, &action, 5) == CONSUMER_DEVICE_REPLAY);
    assert(ConsumerDevice_CancelAction(&device, 1, 1, 6) == CONSUMER_DEVICE_BAD_ARGUMENT);
    assert(ConsumerDevice_CancelAction(&device, 1, 2, 7) == CONSUMER_DEVICE_OK);
    assert(ConsumerDevice_CancelAction(&device, 1, 2, 8) == CONSUMER_DEVICE_OK);
    assert(backend.stops == 1 && ConsumerDevice_OwnsHardware(&device));
    backend.inputs.operation_id = 1;
    backend.inputs.motion = CONSUMER_MOTION_CANCELLED;
    backend.inputs.stopped_and_disabled = true;
    ConsumerDevice_Step(&device, 9);
    assert(Test_Status(&device).state == CONSUMER_STATE_STOPPING);
    backend.inputs.operation_id = 2;
    ConsumerDevice_Step(&device, 10);
    assert(Test_Status(&device).state == CONSUMER_STATE_CANCELLED);
    assert(!ConsumerDevice_OwnsHardware(&device));

    action = Test_Action(3);
    assert(ConsumerDevice_StartAction(&device, 1, &action, 11) == CONSUMER_DEVICE_OK);
    backend.inputs.motion = CONSUMER_MOTION_SUCCEEDED;
    backend.inputs.stopped_and_disabled = false;
    ConsumerDevice_Step(&device, 12);
    assert(Test_Status(&device).state == CONSUMER_STATE_STOPPING && backend.stops == 2);
    backend.inputs.stopped_and_disabled = true;
    ConsumerDevice_Step(&device, 13);
    assert(Test_Status(&device).state == CONSUMER_STATE_COMPLETED);
}

static void Test_LeaseAndStopFault(void)
{
    ConsumerDevice device;
    TestBackend backend;
    Test_Init(&device, &backend);
    uint32_t before_wrap = UINT32_MAX - 700U;
    assert(ConsumerDevice_Heartbeat(&device, before_wrap) == CONSUMER_DEVICE_OK);
    ConsumerDeviceAction action = Test_Action(5);
    assert(ConsumerDevice_StartAction(&device, 1, &action, before_wrap + 1U) == CONSUMER_DEVICE_OK);
    uint32_t expiry = before_wrap + CONSUMER_DEVICE_LEASE_MS;
    assert(ConsumerDevice_Heartbeat(&device, expiry) == CONSUMER_DEVICE_OK);
    assert(Test_Status(&device).state == CONSUMER_STATE_STOPPING);
    assert(backend.stops == 1 && Test_Status(&device).link_epoch == 2);
    action = Test_Action(6);
    assert(ConsumerDevice_StartAction(&device, 1, &action, expiry + 1U) == CONSUMER_DEVICE_NO_LEASE);
    assert(ConsumerDevice_StartAction(&device, 2, &action, expiry + 2U) == CONSUMER_DEVICE_BUSY);
    assert(backend.starts == 1);
    uint32_t timeout = expiry + CONSUMER_DEVICE_STOP_TIMEOUT_MS;
    ConsumerDevice_Step(&device, timeout);
    assert(Test_Status(&device).state == CONSUMER_STATE_FAULT);
    assert(ConsumerDevice_OwnsHardware(&device));
    assert(ConsumerDevice_Heartbeat(&device, timeout + 1U) == CONSUMER_DEVICE_OK);
    backend.inputs.stopped_and_disabled = true;
    backend.inputs.motion_permit = false;
    ConsumerDeviceUpdate update = Test_Update(7);
    assert(ConsumerDevice_PrepareUpdate(&device, 3, &update, timeout + 2U) == CONSUMER_DEVICE_BUSY);
    assert(backend.updates == 0);
}

static void Test_UpdateExclusion(void)
{
    ConsumerDevice device;
    TestBackend backend;
    Test_Init(&device, &backend);
    assert(ConsumerDevice_Heartbeat(&device, 0) == CONSUMER_DEVICE_OK);
    ConsumerDeviceUpdate update = Test_Update(1);
    assert(ConsumerDevice_PrepareUpdate(&device, 1, &update, 1) == CONSUMER_DEVICE_LOCKED);
    ConsumerDeviceAction action = Test_Action(2);
    assert(ConsumerDevice_StartAction(&device, 1, &action, 2) == CONSUMER_DEVICE_OK);
    update = Test_Update(3);
    assert(ConsumerDevice_PrepareUpdate(&device, 1, &update, 3) == CONSUMER_DEVICE_BUSY);
    ConsumerDevice_LocalStop(&device, 4);
    assert(backend.stops == 1 && !Test_Status(&device).link_epoch);
    backend.inputs.motion_permit = false;
    backend.inputs.motion = CONSUMER_MOTION_CANCELLED;
    backend.inputs.stopped_and_disabled = true;
    assert(ConsumerDevice_Heartbeat(&device, 5) == CONSUMER_DEVICE_OK);
    assert(Test_Status(&device).flags & CONSUMER_FLAG_CAN_PREPARE_UPDATE);
    update = Test_Update(4);
    update.version = 2;
    assert(ConsumerDevice_PrepareUpdate(&device, 2, &update, 6) == CONSUMER_DEVICE_BAD_ARGUMENT);
    update = Test_Update(5);
    update.image_bytes = 1025;
    assert(ConsumerDevice_PrepareUpdate(&device, 2, &update, 7) == CONSUMER_DEVICE_BAD_ARGUMENT);
    assert(backend.updates == 0);
    update = Test_Update(6);
    backend.allow_update = false;
    assert(ConsumerDevice_PrepareUpdate(&device, 2, &update, 8) == CONSUMER_DEVICE_BACKEND_ERROR);
    assert(!ConsumerDevice_OwnsHardware(&device));
    update = Test_Update(7);
    backend.allow_update = true;
    assert(ConsumerDevice_PrepareUpdate(&device, 2, &update, 9) == CONSUMER_DEVICE_OK);
    assert(Test_Status(&device).update_request_id == 7 && backend.updates == 2);
    assert(ConsumerDevice_PrepareUpdate(&device, 2, &update, 10) == CONSUMER_DEVICE_REPLAY);
    action = Test_Action(8);
    assert(ConsumerDevice_StartAction(&device, 2, &action, 11) == CONSUMER_DEVICE_BUSY);
    assert(!ConsumerDevice_UpdateHandoffAllowed(&device, 6, 12));
    assert(ConsumerDevice_UpdateHandoffAllowed(&device, 7, 13));
    backend.inputs.update_power_safe = false;
    assert(!ConsumerDevice_UpdateHandoffAllowed(&device, 7, 14));
    backend.inputs.update_power_safe = true;
    assert(!ConsumerDevice_UpdateHandoffAllowed(&device, 7, 15));
    assert(Test_Status(&device).state == CONSUMER_STATE_FAULT);
    assert(ConsumerDevice_OwnsHardware(&device));
}

static void Test_Write32(uint8_t *buffer, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i)
        buffer[i] = (uint8_t)(value >> (i * 8U));
}

static size_t Test_Frame(uint8_t *frame, uint8_t command, uint64_t boot_session, uint32_t id,
                         const uint8_t *payload, uint8_t length)
{
    frame[0] = 0xA6;
    frame[1] = 0x43;
    frame[2] = 1;
    frame[3] = command;
    frame[4] = length;
    frame[5] = 0;
    Test_Write32(frame + 6, (uint32_t)boot_session);
    Test_Write32(frame + 10, (uint32_t)(boot_session >> 32));
    Test_Write32(frame + 14, id);
    if (length)
        memcpy(frame + 18, payload, length);
    Test_Write32(frame + 18 + length, TrackCrc_Compute(frame, 18U + length));
    return 22U + length;
}

static void Test_WireContract(void)
{
    static const uint8_t discovery[] = {
        0xA6, 0x43, 0x01, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x04, 0x03, 0x02, 0x01, 0x6A, 0x22, 0x10, 0x4B
    };
    static const uint8_t discovery_reply[] = {
        0xA6, 0x43, 0x01, 0x81, 0x18, 0x00, 0xF0, 0xDE, 0xBC, 0x9A, 0x78, 0x56,
        0x34, 0x12, 0x04, 0x03, 0x02, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
        0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x21, 0x13, 0xC3, 0xC8
    };
    ConsumerDevice device;
    ConsumerDevice_Init(&device, NULL, TEST_SESSION);
    uint8_t frame[CONSUMER_LINK_MAX_FRAME + 1U], reply[CONSUMER_LINK_REPLY_BYTES];
    size_t reply_size;
    assert(ConsumerLink_HandleFrame(&device, discovery, sizeof(discovery), reply, sizeof(reply),
                                    &reply_size, 0) == CONSUMER_LINK_OK);
    assert(reply_size == sizeof(discovery_reply) && !memcmp(reply, discovery_reply, reply_size));
    assert(ConsumerLink_HandleFrame(&device, discovery, sizeof(discovery) - 1U, reply, sizeof(reply),
                                    &reply_size, 0) == CONSUMER_LINK_BAD_FRAME);
    assert(!reply_size);
    assert(ConsumerLink_HandleFrame(&device, frame, sizeof(frame), reply, sizeof(reply),
                                    &reply_size, 0) == CONSUMER_LINK_BAD_FRAME);
    assert(ConsumerLink_HandleFrame(&device, reply, sizeof(reply), frame, sizeof(frame),
                                    &reply_size, 0) == CONSUMER_LINK_BAD_FRAME);

    TestBackend backend;
    Test_Init(&device, &backend);
    size_t length = Test_Frame(frame, 2, TEST_SESSION, 1, NULL, 0);
    frame[length - 1U] ^= 1;
    assert(ConsumerLink_HandleFrame(&device, frame, length, reply, sizeof(reply),
                                    &reply_size, 1) == CONSUMER_LINK_BAD_CRC);
    assert(!Test_Status(&device).link_epoch && !reply_size);
    frame[length - 1U] ^= 1;
    assert(ConsumerLink_HandleFrame(&device, frame, length, reply, sizeof(reply) - 1U,
                                    &reply_size, 1) == CONSUMER_LINK_BAD_ARGUMENT);
    assert(!Test_Status(&device).link_epoch);
    assert(ConsumerLink_HandleFrame(&device, frame, length, reply, sizeof(reply),
                                    &reply_size, 1) == CONSUMER_LINK_OK);
    assert(Test_Status(&device).link_epoch == 1 && reply[18] == CONSUMER_DEVICE_OK);
    uint8_t payload[20] = {0};
    Test_Write32(payload, 1);
    Test_Write32(payload + 4, 60);
    Test_Write32(payload + 8, TEST_MODEL);
    Test_Write32(payload + 12, TEST_CALIBRATION);
    Test_Write32(payload + 16, 0xABCD);
    length = Test_Frame(frame, 3, TEST_SESSION, 2, payload, sizeof(payload));
    assert(ConsumerLink_HandleFrame(&device, frame, length, reply, sizeof(reply),
                                    &reply_size, 2) == CONSUMER_LINK_OK);
    assert(reply[18] == CONSUMER_DEVICE_OK && reply[19] == CONSUMER_STATE_RUNNING);
    assert(backend.starts == 1 && backend.action.action_crc32 == 0xABCD);

    ConsumerDevice_Init(&device, NULL, TEST_SESSION + 1U);
    assert(ConsumerLink_HandleFrame(&device, frame, length, reply, sizeof(reply),
                                    &reply_size, 3) == CONSUMER_LINK_OK);
    assert(reply[18] == CONSUMER_DEVICE_BAD_SESSION && reply[19] == CONSUMER_STATE_LOCKED);
    ConsumerDevice_Init(&device, NULL, 0);
    assert(ConsumerDevice_Heartbeat(&device, 0) == CONSUMER_DEVICE_LOCKED);
    assert(!Test_Status(&device).flags);
}

int main(void)
{
    Test_RemoteAction();
    Test_LeaseAndStopFault();
    Test_UpdateExclusion();
    Test_WireContract();
    return 0;
}
