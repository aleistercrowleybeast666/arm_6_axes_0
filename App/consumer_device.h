#ifndef __CONSUMER_DEVICE_H
#define __CONSUMER_DEVICE_H

#include <stdbool.h>
#include <stdint.h>

#define CONSUMER_DEVICE_LEASE_MS 1000U
#define CONSUMER_DEVICE_REPORT_TIMEOUT_MS 1000U
#define CONSUMER_DEVICE_STOP_TIMEOUT_MS 1000U
#define CONSUMER_DEVICE_STM32_TARGET 1U

typedef enum
{
    CONSUMER_DEVICE_OK = 0,
    CONSUMER_DEVICE_BAD_ARGUMENT = 1,
    CONSUMER_DEVICE_BAD_SESSION = 2,
    CONSUMER_DEVICE_NO_LEASE = 3,
    CONSUMER_DEVICE_REPLAY = 4,
    CONSUMER_DEVICE_LOCKED = 5,
    CONSUMER_DEVICE_BUSY = 6,
    CONSUMER_DEVICE_MODEL_MISMATCH = 7,
    CONSUMER_DEVICE_BACKEND_ERROR = 8,
    CONSUMER_DEVICE_UNKNOWN_COMMAND = 9
} ConsumerDeviceResult;

typedef enum
{
    CONSUMER_STATE_LOCKED = 0,
    CONSUMER_STATE_READY = 1,
    CONSUMER_STATE_RUNNING = 2,
    CONSUMER_STATE_STOPPING = 3,
    CONSUMER_STATE_COMPLETED = 4,
    CONSUMER_STATE_CANCELLED = 5,
    CONSUMER_STATE_FAULT = 6,
    CONSUMER_STATE_UPDATE_PENDING = 7
} ConsumerDeviceState;

typedef enum
{
    CONSUMER_FLAG_CAN_START = 0x01,
    CONSUMER_FLAG_LOCAL_PERMIT = 0x02,
    CONSUMER_FLAG_LINK_LIVE = 0x04,
    CONSUMER_FLAG_STOPPED = 0x08,
    CONSUMER_FLAG_CAN_PREPARE_UPDATE = 0x10,
    CONSUMER_FLAG_MOTION_CONFIGURED = 0x20,
    CONSUMER_FLAG_UPDATE_CONFIGURED = 0x40
} ConsumerDeviceFlag;

typedef struct
{
    uint32_t request_id;
    uint32_t action_key;
    uint32_t model_id;
    uint32_t calibration_revision;
    uint32_t action_crc32;
} ConsumerDeviceAction;

typedef struct
{
    uint32_t request_id;
    uint32_t staging_id;
    uint32_t target_id;
    uint32_t image_bytes;
    uint32_t version;
} ConsumerDeviceUpdate;

typedef enum
{
    CONSUMER_MOTION_IDLE,
    CONSUMER_MOTION_RUNNING,
    CONSUMER_MOTION_SUCCEEDED,
    CONSUMER_MOTION_CANCELLED,
    CONSUMER_MOTION_FAULT
} ConsumerMotionState;

typedef struct
{
    bool motion_permit;
    bool healthy;
    bool exclusive;
    bool stopped_and_disabled;
    bool update_power_safe;
    uint32_t operation_id;
    ConsumerMotionState motion;
} ConsumerDeviceInputs;

typedef struct
{
    /* One owner task calls these callbacks; they must return without blocking it. */
    /* Only assert healthy or stopped_and_disabled from fresh, applicable hardware evidence. */
    bool (*read_inputs)(void *context, ConsumerDeviceInputs *inputs);
    /* The backend must resolve and validate the exact stored action and recheck its safety gates. */
    bool (*start_action)(void *context, const ConsumerDeviceAction *action);
    void (*stop_action)(void *context, uint32_t operation_id);
    /* Queue a candidate for trusted verification. Never erase Flash or reset from this callback. */
    bool (*queue_update)(void *context, const ConsumerDeviceUpdate *update);
    void *context;
    uint32_t model_id;
    uint32_t calibration_revision;
    uint32_t update_target_id;
    uint32_t update_max_bytes;
    uint32_t installed_version;
} ConsumerDeviceConfig;

typedef struct
{
    ConsumerDeviceState state;
    uint8_t flags;
    uint64_t boot_session;
    uint32_t link_epoch;
    uint32_t action_request_id;
    uint32_t model_id;
    uint32_t calibration_revision;
    uint32_t update_request_id;
} ConsumerDeviceStatus;

/* Context storage belongs to the control task. Only this module changes its fields. */
typedef struct
{
    ConsumerDeviceConfig config;
    ConsumerDeviceInputs inputs;
    ConsumerDeviceState state;
    ConsumerDeviceState stop_result;
    uint64_t boot_session;
    uint32_t link_epoch;
    uint32_t heartbeat_tick;
    uint32_t highest_request_id;
    uint32_t action_request_id;
    uint32_t update_request_id;
    uint32_t report_tick;
    uint32_t stop_tick;
    bool link_live;
    bool motion_uncertain;
} ConsumerDevice;

/* Supply a fresh, nonzero boot identity from a trusted platform source on each boot.
 * Session zero allows status discovery only. NULL config keeps all device adapters disabled. */
void ConsumerDevice_Init(ConsumerDevice *device, const ConsumerDeviceConfig *config,
                         uint64_t boot_session);
void ConsumerDevice_Step(ConsumerDevice *device, uint32_t now_ms);
void ConsumerDevice_GetStatus(const ConsumerDevice *device, ConsumerDeviceStatus *status);
bool ConsumerDevice_OwnsHardware(const ConsumerDevice *device);
void ConsumerDevice_LocalStop(ConsumerDevice *device, uint32_t now_ms);
/* Trusted local boot adapter only. Recheck immediately before a verified handoff. */
bool ConsumerDevice_UpdateHandoffAllowed(ConsumerDevice *device, uint32_t request_id,
                                         uint32_t now_ms);
void ConsumerDevice_UpdateFailed(ConsumerDevice *device, uint32_t request_id);
ConsumerDeviceResult ConsumerDevice_Heartbeat(ConsumerDevice *device, uint32_t now_ms);
ConsumerDeviceResult ConsumerDevice_StartAction(ConsumerDevice *device, uint32_t link_epoch,
                                                const ConsumerDeviceAction *action, uint32_t now_ms);
ConsumerDeviceResult ConsumerDevice_CancelAction(ConsumerDevice *device, uint32_t link_epoch,
                                                 uint32_t operation_id, uint32_t now_ms);
ConsumerDeviceResult ConsumerDevice_PrepareUpdate(ConsumerDevice *device, uint32_t link_epoch,
                                                   const ConsumerDeviceUpdate *update, uint32_t now_ms);
#endif
