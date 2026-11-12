# EIDE single-motor build targets

Open `arm-development.code-workspace` in VS Code. In the EIDE project view,
select the project's build target (configuration):

- `Debug`: motor-output-capable commissioning build, DGUS CRC on.
  This now matches `SingleMotor_CRC1`; it still never auto-enables a motor.
- `SingleMotor_CRC0`: single-motor commissioning; DGUS screen CRC off.
- `SingleMotor_CRC1`: single-motor commissioning; DGUS screen CRC on.

If the new targets are not listed, reload the EIDE project or VS Code window.
Select Debug or the appropriate SingleMotor CRC target, then Build/Rebuild. This does not flash the board.
Outputs are `build/eide/<target>/arm_6_axes_0.{elf,hex,bin}`.

Both SingleMotor targets match the operational macros of CMake motor-crc0/1:
`ARM_SINGLE_AXIS_MODE=1`, `ARM_ENABLE_MOTOR_OUTPUT=1`,
`ARM_NO_MOTOR_BRINGUP=0`, `ARM_EXPERIMENTAL_CASCADE_PID=0`,
`ARM_ENABLE_DGUS_HMI=1`; only `ARM_DGUS_CRC` differs.
Screen CRC has no effect on the separate ASCII debug UART framing.

Output capability is compiled in, not automatic motion authorization.
The existing ID/configuration, current-session reference confirmation,
explicit ARM/RUN, timeout/travel/current-command restrictions and STOP flow
remain required. First use is one isolated, unloaded motor with a physical
power cutoff. No hardware operation was performed by these build checks.

Validation: EIDE 3.27.2 bundled unify_builder 3.11.1, existing EIDE source list
and per-file options, Arm GNU GCC 14.3 rel1, full rebuild and link. The two
single-motor builder parameter files were derived from Debug's actual generated
parameters and the target definitions above; EIDE regenerates them on a normal
UI build. All 43 host regression tests passed after the FatFs correction.
`-Wall -Wextra -Werror` remains enabled; existing vendor-only unused-parameter
exceptions are retained. FatFs now explicitly returns the same invalid-chain
error instead of falling through a preprocessor boundary, and documents its
intentional short-run formatter fallthrough.

## Output capability versus six-axis coordinated control

Debug and fresh firmware CMake configurations now compile output capability ON.
All valid motor IDs can be selected explicitly through the commissioning CLI;
there is no restriction to J1/ID1. Ownership is still one motor per trial.
Single-axis commissioning mode stays ON because the old multi-axis startup path
assumes a STOW posture and can automatically enable/home a fully configured arm.
It is not a six-axis simultaneous-control release. Physical ID mappings and
mechanical zeros remain unassigned/unconfirmed rather than guessed.

CMake host tests default output OFF. A fresh firmware configuration defaults
output ON and commissioning mode ON; existing CMake caches retain their saved
values, so use motor-crc0/1 presets (explicit ON) for reproducible firmware.
An intentional UI-only build must specify ARM_ENABLE_MOTOR_OUTPUT=OFF.
