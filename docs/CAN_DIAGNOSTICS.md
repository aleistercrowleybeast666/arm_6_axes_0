# Read-only CAN diagnosis

Use one isolated, powered motor. These commands do not enable, change its ID,
write parameters, or set zero:

```
can
can hw
motor scan 0
```
After the scan (normally a few seconds), send `motor status`, `can`, `can hw`,
`can rx`, and `can tx`. Preserve the complete responses. A second scan with
host 127 covers ID 0 (the first scan skips its own host ID). Do not run PID/ID
prepare during this diagnostic: prepare sends STOP and may unload the motor.

`motor scan` uses Type17 read 0x7005, NOT Type0 UID discovery. Request ID is
`0x11000000 | host<<8 | motor`, data `05 70 00 00 00 00 00 00`.
Expected reply swaps host/motor fields. Mode is byte4 (0..3).
Discovery 3 means no accepted reply, not proof of no received CAN frames.
Mode matching checks reserved bytes2/3 are zero and its 20ms software-queue-based
window, but ignores bytes5..7 for the uint8 run_mode value. A real motor reply
`ID=0x11000700 data=05 70 00 00 00 33 31 04` established that those unspecified
padding bytes can be nonzero. Discovery and all mode readback consumers now
accept this padding while preserving address/index/value/frame/time validation.
Float parameters still consume and validate all four data bytes4..7.

The diagnostics expose submitted hardware-mailbox frames separately from
successful TX completion. Submission alone is not ACK. Normal-mode TX
completion is stronger bus evidence, but does not prove the intended motor
replied; another CAN node could ACK. Compare counters before and after scan.
RX counts accepted extended DLC8 frames queued by the ISR, not just discovery
matches. Last RX/TX is only one frame, not a full trace. A zero-initialized last
frame before any RX/TX is not evidence of an actual frame.

ESR/TSR/FIFO/BTR are read-only snapshots; no error flags are cleared by the
CLI. TEC/REC/LEC and mailbox state distinguish bus errors from protocol-level
rejections. Counters and tick reset on MCU restart. The old `CAN errors=0`
only counted HAL error callbacks, not successful communication. TX IRQ had
not been connected to NVIC/handler despite its HAL notification being enabled;
it is now connected at the same priority as RX/SCE, with completion/abort
counters. This fixes a diagnostic gap, not a confirmed cause of missing motors.
Existing fault handling is retained and may now observe previously missed TX
errors; do not repeatedly retry motion after a fault.

Clock config: declared 8MHz HSE, PLL 168MHz core, APB1 42MHz; CAN prescaler3,
1+11+2 time quanta = 1Mbps. Actual board clock/power/wiring remain physical
checks. No CAN parameter/ID/motion write or flashing is performed by these
changes. Main controller USB power does not establish motor power.
