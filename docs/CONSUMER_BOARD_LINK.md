# Consumer controller board link v1

The STM32 control task owns the device state, motion authorization and STM32 update exclusion. The ESP may authenticate the phone and receive the complete action or update package before talking to the STM32. The adapter between the two processors is pending a board revision with an approved interface, pin assignment and boot recovery path.

The default application initializes the device with no motion or update adapter and a zero boot session. The compiled legacy prototype keeps its existing disabled motor-output gate. STM32 command dispatch exists as an owner-task API, with no enabled physical reader. The existing prototype USART2 diagnostics are a separate interface.

## Frame

All integers are unsigned and little endian. The transport must deliver one complete frame to the controller, using bounded buffering and resynchronization after partial or invalid data.

| Offset | Width | Field |
| --- | --- | --- |
| 0 | 2 | Magic bytes A6 43 |
| 2 | 1 | Version, 1 |
| 3 | 1 | Command |
| 4 | 2 | Payload byte count, 0–64 |
| 6 | 8 | STM32 boot session |
| 14 | 4 | Request ID |
| 18 | 0–64 | Payload |
| 18 + payload size | 4 | IEEE reflected CRC32 of all preceding bytes |

Total frame size is 22–86 bytes. Bad magic, length, version or CRC produces no reply and no command dispatch. CRC detects transport corruption. It provides no authentication. The wire boot session and link epoch are replay boundaries for a trusted local transport. They provide no device identity or cryptographic proof to an untrusted peer.

Each reply uses the incoming command OR 0x80 and echoes the request ID. It reports the current boot session and a fixed 24-byte payload.

| Payload offset | Type | Meaning |
| --- | --- | --- |
| 0 | u8 | Command result |
| 1 | u8 | Current device state |
| 2 | u8 | Capability and state flags |
| 3 | u8 | Reserved, 0 |
| 4 | u32 | Current live link epoch, or 0 |
| 8 | u32 | Last accepted or dispatched action request ID, or 0 |
| 12 | u32 | Configured model ID, or 0 |
| 16 | u32 | Configured calibration revision, or 0 |
| 20 | u32 | Accepted update request ID, or 0 |

Result codes are 0 OK, 1 malformed arguments, 2 wrong boot session, 3 no live matching lease, 4 replay, 5 locked, 6 busy, 7 model/calibration mismatch, 8 backend error, and 9 unknown command. Device states are 0 locked, 1 ready, 2 running, 3 stopping, 4 completed, 5 cancelled, 6 fault, and 7 update pending. Flag bits 0–6 are can start, local motion permit, live link, confirmed stopped and disabled, can prepare update, motion adapter configured, and update adapter configured. Bit 7 is reserved.

Example discovery request with ID 0x01020304 and session zero, encoded as hex:

    a643010100000000000000000000040302016a22104b

Example reply from an unconfigured adapter with test session 0x123456789abcdef0:

    a64301811800f0debc9a78563412040302010000000000000000000000000000000000000000000000002113c3c8

## Commands

| Command | Payload | Behavior |
| --- | --- | --- |
| 1 status | Empty | Session zero discovers the controller. Returns configuration, state and tracked IDs. |
| 2 heartbeat | Empty | Requires the current nonzero boot session. Establishes or maintains the lease and returns its epoch. |
| 3 action start | u32 epoch, action key, model ID, calibration revision, action CRC32 | Requests the complete controller-visible action identified by the key. Header request ID identifies the operation. |
| 4 action cancel | u32 epoch, action request ID | Requests cancellation of that operation. Cancellation is idempotent and waits for stop confirmation. |
| 5 STM32 update prepare | u32 epoch, staging ID, target ID, image bytes, version | Queues a candidate for the trusted update adapter while holding the motion/update exclusion. Target 1 identifies the STM32 controller role. |

The trusted STM32 platform must provide a fresh nonzero boot session. After status discovery, keep the lease alive with 250 ms heartbeats. These are provisional integration timings. A 1 s lease expiry invalidates the epoch and requests a stop for a running action. Reconnection returns a new epoch. The host must explicitly request any subsequent start. Start and update prepare share a strictly increasing nonzero request ID counter within a boot session. A correctly formed request with a current lease consumes its ID even when later refused by the controller or adapter. After a timeout, read status and reconcile the relevant ID. An ESP implementing mutating commands must persist its highest issued ID for the active STM32 boot session before sending a start or prepare request so an ESP reboot preserves the sequence.

The adapter gate requires current, healthy exclusive device feedback, verified stopped and disabled outputs, a local motion permit, and the exact model and calibration revision. The trusted motion adapter must resolve the key to an immutable device action, validate actual stored bytes and digest as well as limits and start pose, and provide fresh feedback tied to the operation ID. A model ID or CRC match alone does not validate geometry or calibration. The board-specific adapter owns CAN frames and motion setpoints through the qualified motor and safety interfaces.

The terminal action response requires matching fresh feedback and confirmation of stop and drive disable. Lost lease, local stop, stale/unsafe feedback or a backend failure initiates a stop. An unconfirmed stop latches fault and holds hardware ownership. The physical stop, brake and load-retention hardware are required for issues the controller cannot stop reliably through the link.

## STM32 update handoff

The motion permit must be off, the controller must have fresh stopped/disabled confirmation and exclusive ownership, and the update power conditions must be healthy. The candidate must name the configured target, fit the configured image size and declare a newer version. The application API then queues the candidate and latches update ownership. These early checks do not validate authenticity.

A board-specific trusted verifier must authenticate the signed manifest and exact staged bytes with a maintained cryptographic implementation, enforce the real hardware compatibility and rollback policy, then use the local handoff gate immediately before granting the bootloader control. If conditions fail or the verifier rejects the candidate, leave actuation locked until maintenance or reboot. The wire protocol provides no erase, flash-write, forced reboot, or remote handoff operation.

The F407 application linker layout is still the legacy prototype layout. Internal Flash installation belongs to the future protected boot stage. Define a separate protected boot stage and application partition, trusted keys, verified ESP staging and recovery access before deployment. Because this F407 uses one bank, reserve an independent recoverable image copy and make interrupted installation restart or restore from a verified image. Validate power interruption at every erase/program/boot-commit boundary. Keep motor outputs inhibited throughout boot and update recovery. A joint must remain mechanically supported when torque is removed.

The physical board-link adapter, new motor backend, STM32 image installer, key provisioning, bootloader and device pin assignment remain pending board integration. The host fixture exercises the state machine and binary protocol.
