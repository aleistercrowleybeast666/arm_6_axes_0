# One-command CyberGear ID change

Physically connect only one supported/unloaded motor. If its confirmed current
ID is 7 and the desired ID is 6 (host 0), send exactly once:

```
motor id change 7 6 0 isolated
```

The initial response is queued/working, NOT completion. After about one second,
read `motor id status`. No manual session/nonce/UID copy is required. State8,
result0 and write_attempted1 mean the protocol sequence verified the new ID
returned the same UID and the old ID stayed silent in its observation window.
It does not prove no silent duplicate physical devices exist.

The command performs STOP (can unload), old-ID Type0 UID read, destination
vacancy probe, another STOP, exactly one Type7 attempt, same-UID readback at the
new ID, then old-ID silence check. It never enables motor motion. No blind
Type7 retry: state10 UNKNOWN after a possible write blocks a fresh transaction;
inspect the actual ID before any recovery. State9 REJECTED before a write and
write_attempted0 means this transaction did not issue Type7.

`fail_phase` records the phase before rejection/unknown; `fail_age_ms` records
elapsed time in that phase, and `fail_gap_ms` time since its last service tick.
Phases: 1 STOP_OLD, 2 READ_OLD_UID, 3 CHECK_NEW_VACANT, 4 MANUAL_CONFIRM,
5 CONFIRM_STOP, 6 VERIFY_NEW_UID, 7 VERIFY_OLD_SILENT. Phase0 means no failure.
Destination silence for100ms passes phase3; an occupied destination rejects it.
No-response phase3 is NOT an error timeout. Interruption/cancel after a write
is UNKNOWN, never a claim of rollback.

The older `motor id prepare ...` plus explicit `confirm` remains available;
its human confirmation window is now60 seconds. The new `change` command
confirms internally immediately after the same checks; it does not wait60s.

Vendor manual page35 section4.1.1 defines Type0 answer Byte0..7 as the 64-bit
MCU unique identifier, source motor in ID bits23..8 and destination0xFE.
Observed UID6f3d313130333104 is retained as eight raw bytes. Matching tail bytes
in a Type17 uint8 reply are not a reason to discard a valid Type0 UID frame.
No real motor ID was changed during the unit/build tests.
