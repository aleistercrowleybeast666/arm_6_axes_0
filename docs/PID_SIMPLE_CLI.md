# Single-motor PID: direct operator commands

New interface: no manual session/nonce copying, no 3-second enabled deadline.
One physically isolated and supported/unloaded motor only. Do not test a
loaded assembled arm: enabled idle is ZERO CURRENT, not position holding.
Keep an independent physical power cutoff. Software current clamp is not a
verified motor-internal hardware current limiter in mode3.

Example below assumes confirmed ID6, host0, confirmed profile0 (4pi encoding).
These values must match the actual selected motor. Selection and gains are RAM
only and reset on MCU restart. Selection does not send CAN or enable a motor.

```
motor pid select 6 0 0 100 -50 50 isolated
motor pid selected
motor pid gains pos 1 0 0
motor pid gains vel 0.1 0 0
motor pid get
motor format firewater
motor pid stream on
motor pid enable on
motor pid status
```

The gains above are small starting trials, NOT hardware-tuned gains. Select
parameters: ID HOST PROFILE current-command-cap-mA lower-mrad upper-mrad.
The example uses100mA software clamp and -50..+50mrad (about+-2.86degrees)
clearance around a freshly captured enable reference. The motor may unload
while enable-on checks STOP, mode3 and zero-current readback. It then confirms
this local reference and enables internally, verifying again before READY.
This local reference is not a permanent mechanical zero or six-axis mapping.

Wait for state5 with result0 and enabling0. It can stay enabled while waiting
for the next command: no timed manual ARM/RUN exchange is required. MCU still
requests real feedback and monitors limits/faults without a PC heartbeat.

```
motor pid angle 1 1000
```

Angle is an absolute target **relative to the current enable-session reference**
in degrees, with a per-move time limit in milliseconds. Repeating angle1 does
not request another+1degree. It is not an absolute factory/robot joint angle.
For velocity:

```
motor pid speed 2 500
```

This requests+2degrees/second for at most500ms. Negative values reverse the
command. Both commands require state5; commands while moving/settling reject,
not queue or silently supersede. Each move is limited to1..2000ms and at most
100mrad travel plus the selected local clearance bounds. Speed ceiling remains
0.1rad/s (about5.73deg/s). Angle targets outside the selected window reject.
Time limit is not a guarantee the target was reached. After each move the MCU
clears queued current commands, outputs zero current, waits for new low-speed
feedback (state10), then returns to state5. If it does not settle within200ms,
it requests STOP/disable instead. Zero current can coast or unload; no position
holding is promised. Boundary/temperature/current/feedback faults still disable.

```
motor pid enable off
motor pid status
```

`motor pid stop` is equivalent. Off during asynchronous enable cancels it, with
no later automatic resume. Confirm state8/stop_confirmed1. CAN failure can
prevent physical disable, so cut power if motion or fault state is uncertain.
For gain edits, off first, edit gains, then enable on to create a fresh reference.
Reset never auto-enables and clears selected motor/config/gains. Fault state9
is not blindly re-armed. Read status and diagnose before restarting.

States:0 idle,1 preparing,2 legacy manual-ready,3 enabling,4 verifying,
5 enabled zero-current standby,6 running,7 stopping,8 off/done,9 tripped,
10 settling. stop_from/stop_reason preserve the initiating stop cause even if
stop acknowledgement later times out. Raw session/nonce fields remain for old
interfaces/diagnostics but are not inputs in this workflow. Old explicit
prepare/confirm/arm/run and GUI retain their bounded3s experiment behavior.

VOFA:115200 8N1, ASCII commands with newline, FireWater engine. PCF channel
layout is unchanged (time, target/actual position, target/actual speed,
command/actual current, current-valid, current-age, state, velocity-mode).
Curves emit during RUNNING from real feedback. Do not plot invalid measured
current as a real number: iq_valid0 uses an invalid sentinel. No real motor
motion or flashing was performed in the implementation/build tests.
