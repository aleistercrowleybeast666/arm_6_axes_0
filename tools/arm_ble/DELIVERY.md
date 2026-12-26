# 麟巧 Arm-R9F 蓝牙台架版

适配 SRA 1.4，模型 `4425ba64`，BLE v1。开发与验证用，不对外发布。旧的 `release/consumer` 设备包与本版不配套。

## 无需硬件即可体验

- Windows x64 请解压整个 `LinqiaoArmBLE-win-x64.zip`，进入 `LinqiaoArmBLE`，运行 `LinqiaoArmBLE.exe`。不要只复制 EXE。
- Android 10 及以上可安装 `LinqiaoArmBLE-android.apk`。这是独立包名的开发签名 APK，使用系统 WebView。尚无 iOS 包。
- 点“离线演示”体验点动、回位、视角切换和停止。`desktop-demo.png`、`phone-demo.png` 均为离线界面截图。`model-check.json` 为可选的模型复算结果。
- 连接设备时需打开蓝牙，选与机身编号一致的 `LQ-` 设备，首次连接只显示状态，无需加入热点。旧固件可能只显示信息。请先读仓库 `docs/ARM_R9F_BLE.md` 和 `docs/ARM_R9F_HANDOFF.md`。

## 配套固件，仅限工程人员

`Arm-R9F-firmware.zip` 解压后按下表识别镜像。**禁止带载、悬空或依靠电机支撑时升级、复位或断电。** 首次联调在独立支撑、人员隔离、具备实体急停及防坠措施的台架进行。

| 空白板有线安装 | 镜像 | 起始地址 |
| --- | --- | --- |
| G474 常驻引导 | `stm32/boot/consumer_g474_bootloader.bin` | `0x08000000` |
| G474 首次联调只读应用 | `stm32/monitor/consumer_g474_no_j3.bin` | `0x08008000` |
| G474 可运动工程应用 | `stm32/motion-test-only/consumer_g474.bin` | `0x08008000`，与只读版二选一 |
| ESP32-S3 8 MiB 引导 | `esp32s3/bootloader/bootloader.bin` | `0x0000` |
| ESP32-S3 分区 | `esp32s3/partition_table/partition-table.bin` | `0x8000` |
| ESP32-S3 初始 OTA 数据 | `esp32s3/ota_data_initial.bin` | `0x15000` |
| ESP32-S3 无线应用 | `esp32s3/linqiao_wireless.bin` | `0x20000` |

以上为本次空白板地址。已有程序、分区或 OTA 元数据时，先核对版本、备份与恢复条件。升级仅用目标芯片对应的应用 BIN，不能用 ZIP、引导程序或分区表。详见仓库 `docs/CONSUMER_G474_QUICKSTART.md`。

- `no_j3` 为历史目标名。现版轮询全部六轴，仍发送失能和查询帧，不承重。
- 软件把首次六轴有效反馈当成前趴姿态。显示正确不能证明机械位置正确。摆错时禁止运动，回初始位不能代替寻找机械零位。
- 运动版假设外部保护生效，不能检测支撑与实体急停。确认独立保护和零位后方可评估带电联调。授权需保持连接，短按松开 SW2 并输入本机无线升级密码。长按 3 秒会清除网络配置并恢复默认密码。
- 单步为 0.5°、1°、2°，回初始位为六轴联动。软件停止只请求停止本次蓝牙操作。断线与未确认停止时按独立保护流程处理。故障、掉电和升级都可能失去保持。
- 默认口令和明文维护接口仅限隔离测试环境。本轮没有给实物刷入固件、运行电机或做手机实机蓝牙验收。SHA256SUMS.txt 供本地传输校验，无法代替发布者签名。
