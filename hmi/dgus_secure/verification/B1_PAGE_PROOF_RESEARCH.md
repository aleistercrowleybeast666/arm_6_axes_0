# B1 page-proof helper: bounded official-document research

2026-11-02. This note distinguishes documented interfaces from unverified physical behaviour. No serial/hardware test has been run by this helper.

## Authorised selected variant

Per parent approval, every page has one ordinary FE08 helper with Key CT enabled, key code E0. On first press only, copy **4 bytes** from system VP0014 (PIC_Now and adjacent GUI_Status) to VP574A. Held/release modes are zero. Page switch and press effect are disabled. The editor rectangle is 2×2 at (0,0); the compiler's actual keyed-coordinate encoding must be inspected in real 13.bin. This helper never sends an ordinary VP5600 business command.

MCU sequence, with only one pending page proof:

1. Invalidate action permission.
2. Write one complete VP5740 block: fresh nonce128, permit32, then FFFF/FFFF (12 words total). The invalid page/status must be part of the same write as the fresh marker.
3. Trigger D4 operation `[5AA5,0004,FFE0,0001]`.
4. Read all 12 words at VP5740. Only the exact current marker, expected page ID and GUI_Status=0 may pass. Missing helper, unsupported value, FFFF, timeout, busy status or old marker must leave permission invalid. A bare old 0014 read response is not a fallback proof.

CRC-off D4 example from the documented field layout: `5A A5 0B 82 00 D4 5A A5 00 04 FF E0 00 01`. Production firmware must use its existing CRC-aware frame builder rather than hardcode one CRC mode.

## Official evidence actually inspected

Source: [T5L DGUSII Application Development Guide V2.921](https://ecdn6.globalso.com/upload/p/1355/source/2026-03/T5L_DGUSII-Application-Development-Guide-V2.921.pdf), local checked copy `dwin-guide-v2.921.pdf` / `dwin-guide.txt`.

- §2.6, PDF page17 / printed16: the 128KB RAM is word-addressed 0000–FFFF; 0000–0FFF is the system variable interface. It states that a state variable's value resides in the memory space pointed to by its address.
- §5.1, PDF page51 / printed50: VP0014 is read-only PIC_Now, and VP0015 is GUI_Status (0 idle; 1 processing 13/14 configuration).
- §5.1, PDF page66 / printed65: D4 starts an operation with 5AA5, mode4 is press+release; when keying is configured in 13.bin, X=FF:keycode and Y=0001 trigger the corresponding key function.
- §6.8, PDF pages108–110 / printed107–109: ordinary FE08 mode1 copies LEN bytes from VPnS to VPnT and returns the target in DGUS serial format. Mode2/3 are not applicable to T5/T5L. CFG05.4 automatic upload must be enabled.
- VP00F0 was explicitly checked and is the music-stream playback interface. It is **not** a general RAM-copy command in this guide.

Combining these interface descriptions supports a standard-DGUS implementation without C51. The inspected official material does **not** contain a direct worked PIC_Now0014→user-VP FE08 example. No external source found during bounded official-source research closes that physical test gap.

## Required physical-screen assumptions

The selected implementation assumes FE08 source0014 returns the live system values described by the shared RAM map; E0 invokes the helper associated with the active page; and D4/keying timing does not introduce an unsupported touch-state interaction. These must remain explicit screen acceptance items. An offline model can test the protocol's response to failures, but cannot prove these screen-kernel behaviours.

The proof is not a hardware emergency stop and does not guarantee physical serial delivery. Motor output stays disabled by default. Unsupported or missing proof must deny permission, never weaken the check.

## Considered but not selected

A normal-coordinate, per-page constant proof source could avoid the system-variable-copy assumption, at the cost of seven separately refreshed source blocks. The parent chose the explicit0014-copy/keying variant; no such alternate protocol has been implemented by this helper.
