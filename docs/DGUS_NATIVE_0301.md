# MCU0301 implementation handoff — 2026-11-02

MCU implementation is frozen for independent review. It is built and host-tested; no serial device, board, motor, programmer, EDA window, or DGUS UI was operated by this MCU subtask. No commit/push/ref update was made.

Repository: `D:/stm32_project/arm_6_axes_0`, branch `feature/dwin-dgusii-hmi`, HEAD `c2681a1d88fa1f1a4f46a712d597bd4d47342e76`. The existing 505-file dirty baseline is preserved. `frozen_mcu_delta.json` and `mcu_delta_from_505.patch` describe this task alone (10 existing files modified, 7 files added), rather than attributing all prior uncommitted work to this task. HEAD/main/pre-hmi-baseline tag refs were compared and are unchanged.

## Production/native contract

Only `HmiDgus_InitSecure(...,HmiEntropy_Hardware,...)` is used by the production UI task. The old `HmiDgus_Init` and 0200 VP5000/5020 inputs remain isolated host fixtures; ordinary legacy input is rejected in secure mode. A correctly framed legacy or new software STOP remains accepted independently.

Input VP5600 is exactly 12 words, big-endian words/dwords:

| Words | Meaning |
|---|---|
| 0 | 0301 version |
| 1 | wire action: 8000h OR action = physical press; action = release/execute; 4000h OR action = query only |
| 2..9 | MCU-issued 128-bit session, four 32-bit words in order |
| 10..11 | one-time 32-bit permit |

Actions, in hex: 04 cancel recording, 06 finish recording; 10 operations, 11 files; 20 home, 21 small, 22 medium, 23 large; 30 request start confirmation, 31 confirm start, 32 return/cancel dialog; 40 refresh files, 41 previous, 42 next; 50..52 select a displayed file row; 60 use selected file, 61 request deletion confirmation, 62 confirm deletion. These retain the existing MCU business semantics; no jog, motor enable, or new recipe was added.

Native FE08 mode01, LEN=24 bytes, TARGET=5600. For each action, RELEASE source=`6000h + action*20h`; PRESS source=RELEASE+10h. The persistent/hold stage is disabled. The MCU accepts release only after a press of the same action/permit and consumes the permit before checking disabled/busy/business rejection. A held contact cannot execute when a new view/session updates its source memory. All 40 source writes are read back before ordinary input is armed; a dropped source frame causes automatic republishing, rather than a permanently dead control.

STOP uses action0005, any session/permit, and does not require press/release/connection/RNG. Its constant source is60A0 (native press and release can both use it). MCU rewrites this source every250ms, including RNG failure. The native initialization resource should also initialize it so it exists before first MCU exchange. STOP is a best-effort serial software stop, **not a hardware emergency-stop guarantee**. Complete legal payloads are not scanned for embedded STOP bytes. Existing bounded parser recovery and periodic idle service remain in place.

## Fresh session and link

`BSP/hmi_entropy.c` uses the STM32F407 CMSIS RNG registers; it does not enable a missing HAL RNG source. It enables only RNG's AHB2 clock and RNGEN; PLL48 configuration shared with SDIO is not changed. DRDY-gated reads, pre/post-read clock/seed error checks, a discarded first value, a continuous repeated-word check, and bounded10ms/iteration budgets fail closed. No tick/UID/PRNG fallback exists. Host determinism exists only in explicitly named test fixtures, never in the firmware include/link path.

A session is four hardware-generated words. Uniqueness across complete MCU power cycles is probabilistic (128-bit healthy-RNG assumption), not a persistent mathematical epoch guarantee. All-zero or repeated newly-issued session values are rejected. The previously-issued value remains retained on an entropy failure. Permit exhaustion rotates the session and requires another handshake.

The MCU writes VP5700 `[0301,007F,session128,probe32]` and reads it, using a new probe every250ms. VP5730 `[0301,007E,session128,0]` is written **once per session** and read alongside each probe; it is never silently repaired on an ordinary view update. Matching current probe and guard establish/refresh the link. Screen XRAM reset, RX gap/error, a two-second liveness failure, or reset revokes the permit and rotates the session. The production task directly latches software STOP and clears queued work on an established-link→disconnected transition. Reconnection never starts a motion request automatically.

No screen OS timer, C51 RNG, journal, BEGIN/END transient mailbox, or 44-word screen algorithm is required. Ordinary DGUS VP read replies provide this handshake/liveness mechanism.

## Auto-upload and actual pages

Before the link is established, the MCU reads System_Config VP0080, two words. If automatic variable upload bitD0.4 is off, it writes `[5A,00,00,(oldD0&~40h)|10h]`, then reads back and verifies the change. Read-only CRC/load/mode/sensitivity and writable touch audio/standby/orientation are preserved. Reserved bit6 is written0. Configuration failure keeps ordinary inputs disabled and shows a diagnostic. This is the official DGUSII V2.921 System_Config interface (local guide printedp52); no unknown model LCD timing or CFG is written. CRC is not switched at runtime. The CRC0 and CRC1 MCU binaries must be chosen to match the screen's existing setting.

The MCU is the sole picture dispatcher. It writes PIC_Set0084 `[5A01,picture]`, then obtains the tagged page proof described below before ordinary authorization. Picture mapping:0 operations,1 files,2 start confirmation,3 delete confirmation,4 running/waiting,5 recording,6 result/fault. Native business FE08 controls use NoPageSwitch. Untagged PIC_Now0014 replies are ignored as authorization, even when they contain the expected page and idle values.

B1 repair: every native picture requires an auxiliary FE08 helper with unique Keying E0, SOURCE0014, TARGET574A, LEN4 bytes, press mode01, hold/release disabled, NoPageSwitch. It never writes business VP5600. MCU writes5740 as one12-word block `[session128,permit32,FFFF,FFFF]`, then reads that exact seed back **before** triggering the helper. It writes documented TP_Simulation00D4 `[5AA5,0004,FFE0,0001]`, waits40ms, and reads5740's entire12 words. Only matching current session+permit, expected PIC_Now and GUI_Status0 open authorization. A mismatch or200ms seed/final-proof deadline invalidates the permit and restarts publication; a missing helper/copy leaves poison and cannot pass. Seed, trigger and read retries are bounded. Helper574A automatic uploads cannot arm, cancel or reset ordinary physical press/release state.

This is an explicit documented-combination assumption, **not physical proof**: GuideV2.921 section2.6 (printedp16) places0000..FFFF in shared VP RAM with0000..0FFF reserved for system variables; section5.1 (printedp50) defines0014 PIC_Now/0015 GUI_Status; section6.8.1 defines generic FE08 SOURCE-to-TARGET variable copy; section5.1 (printedp65) documents D4 keying X=FF:key/Y=0001. Those together support copying the live system VPs into the tagged proof, but no official example specifically copying0014 was found, and actual screen-system-VP/copy/keying/render timing is still a required integration test. Arbitrary unsupported firmware behavior is outside that assumption. Do not substitute historical0014 replies or untagged helper uploads if this test fails; the MCU has no fallback that arms ordinary inputs. The7-helper native13 resource must actually be regenerated and checked by the parent.

## Tagged visible view — authoritative new production addresses

The historical GUI v2 CSV/Python fixtures at5300/5500 describe0200 and are not the production0301 map.

Every production display block is42 words: session128 (8 words), permit32 (2), then32 visible words. One serial write/read contains the entire block, so an old same-name response cannot be mistaken for this view just because a later independent commit marker is fresh. Maximum read reply is93 bytes including CRC, within the99-byte parser/frame limit. Host regression explicitly substitutes a historical same-name response while the actual target label remains different; authorization stays closed.

- Text row block start=`7000h + row*30h`, row0..12; native text VP=`700Ah + row*30h`.
- Status block start7500; native status base750A,32 words.
- Prefix words are not native display data. Native controls must start at+10 words.
- Text rows preserve existing semantics:0 current/selected action,1 result/instruction,2 device/CAN state,3 motor state,4 force state,5 storage state,6..8 file rows,9 complete delete target,10 output gate,11 chosen name first part,12 continuation.
- Status offsets preserve the existing32-word model, except offset0 is0301:1 short token;2 logical main page;3 mode;4/5 controls mask;6 choice;7 selected row;8 first;9 count;10/11 page/total;12..14 progress/samples/elapsed;15 startup;16 robot;17 operation;18 command result;19 operation result;20 track/file result;21 storage error;22 flags;23 motor count;24/25 catalog revision;26/27 legacy revision diagnostic;28 latest GUI result;29 link;30 CRC;31 rows.

The MCU freezes target names, selected/custom names, catalog bytes/revision, dialog, active command, allow-mask, readiness/output flags and relevant results with byte-for-byte comparison. Confirmations are cancelled if their copied business target no longer matches the visible selection, including catalogue byte changes that forgot to advance revision. It first invalidates input, publishes all14 tagged display blocks, reads all back, confirms the native page, writes/read-verifies all action sources, then arms. Progress-only updates touch only status offsets12..14 and cannot change an action target.

## One request, exact acknowledgement, bounded response history

VP5720 reply is14 words `[0301,action,session128,consumedPermit32,state,ArmResult]`. State0 UNKNOWN,1 RECEIVED,2 local navigation APPLIED,3 business QUEUED,4 DISPATCHED attempt,5 REJECTED,6 CANCELLED before dispatch. DISPATCHED/ARM_OK is business dispatch acceptance, **not trajectory/file completion**; existing operation/file snapshots carry actual completion.

Eight cached replies retain exact `(session,permit,action)` identities. Queued business entries are pinned; the production GUI allows at most one tracked business command. Identical duplicates/query-only inputs return cached status and never execute. A finite-cache miss/query returns UNKNOWN without creating work. MCU reset loses the RAM history; users must check device/file state, never automatically resubmit an old start/delete. Link reset preserves cached known results; queued, not-yet-dispatched work receives an exact cancellation result. Accepted running/file I/O outcomes remain represented by existing operation snapshots.

`CommandManager_SubmitTracked` assigns nonzero boot-lifetime ticket32 (exhaustion rejects rather than wraps). Control-task completion is published after its operation snapshot is committed. The UI obtains the exact ticket result, refreshes the app snapshot, and acknowledges only that request. Global command_revision cannot accidentally settle another command. Queue clearing returns cancellation by ticket. A prior response must be read back at5720 before the next ordinary permit is armed; lost reply writes are retried. Standard FE08 has no invented screen-side retransmission state: a wholly lost press/release upload causes no command; the user can make a new physical click while its immutable unconsumed permit remains current. No timed automatic retry generates a new start/delete.

## Verification and remaining physical work

Final logs: `validation.json`, `host_tests.log`, `firmware_crc_on.log`, `firmware_crc_off.log`, `firmware_hmi_off.log`, `eide.log`, `invariants.log`. All final commands returned0; CTEST25/25. The17 pre-existing host tests cover F1–F4/F6, earlier UI semantics/contract mutations and UART/transport gates; the8 added tests comprise secure native-model CRC0/1 plus6 isolated hardware-RNG-register scenarios.

Secure scenarios include stale/duplicate/rejected/busy requests; two-end reboots; screen guard reset; permit/tick wrap; long filenames; immutable delete/start targets; exact delayed business acknowledgements; cancel/stop/link loss; cache expiry and recovery; dropped request/reply/source writes; historical same-name display responses; held contact through view changes; page0..6 and missing page feedback; System_Config preservation for all16 audio/standby/orientation combinations; malformed long prefix+complete STOP+silence; legal embedded payload; drip bytes and clock wrap; and RNG failure/repeated session.

`negative_results.json` records four expected failures in temporary, isolated mutant executables: ignore the tagged marker for display comparisons, or rewrite the session guard on every context invalidation, each CRC0/1. Production source was not mutated. These confirm the new counterexamples detect the two repaired failure modes.

Firmware CRC-on: Flash94460B, RAM54352B, CCM49152B. CRC-off same allocation. HMI-off: Flash75044B, RAM48808B, CCM49152B. EIDE: Flash94456B, RAM54360B, CCM49152B. `frozen_mcu_delta.json` contains all ELF/HEX/BIN SHA256s and raw byte lengths. Default motor output remains0; frozen geometry/limits/motor gains/IDs/direction configuration were not changed. No dynamic allocation was added.

Remaining: parent-owned native DGUS Open/Generate/resources and real tool screenshots; screen hardware/firmware compatibility, actual frame/CRC/baud/FE08 behavior, page/render order, font/full-name display, RS232 polarity/power/interface, and separate reboot/link-loss behavior on the actual screen/MCU. This subtask did no electrical or motion acceptance. Serial loss can prevent software STOP delivery. Hardware emergency-stop, motor IDs/directions/gains/limits and each axis still require the user's physical checks and separately controlled validation.


## B1 review evidence

`page_review_20261102/before_counterexample.log` records the actual pre-fix failure for both CRC modes: page writes were discarded, the real model remained onpage0, a legitimate historical0014 page1/idle response was supplied, and the erroneous `exposed=true` tripped the new assertion. After the fix, that same test passes. Additional same-executable cases cover a historical full proof with an old permit; single lost seed/trigger and seed/final-proof read recovery; persistent missing helper/copy loss/GUIbusy/seed or proof-read loss staying closed; and helper-upload isolation from real button edges. The final complete matrix remains25/25 and all four builds/invariants return0.

`page_review_20261102/elf_output_gate_evidence.json` plus four disassembly logs are linked-artifact evidence: in each actual ELF, CanTransport_ArmOutput returns ARM_OUTPUT_DISABLED(4), and valid-input CanTransport_Submit does likewise; the only calls in those gates are enter/exit critical sections, with no armed/queue stores. This proves the compiled default gate, not runtime/electrical behavior. Default motor header and geometry remain unchanged.
