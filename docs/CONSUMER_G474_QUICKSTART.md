# 手机直连版的使用和首次装机（Arm-R9F）

**Arm-R9F** 控制器由 STM32G474RET6 和 ESP32-S3-MINI-1-N8（8 MiB Flash）组成。当前 SRA 1.4 工作树用 FDCAN1 经典 CAN 1 Mbit/s 控制 J1/J4/J5/J6（小米 CyberGear，ID 1/4/5/6），用 USART3 4 Mbit/s RS-485 控制 J2/J3（宇树 GO-M8010-6，ID 2/3，减速比 6.33:1）。[蓝牙控制台](ARM_R9F_BLE.md)适用于模型 `4425ba64`。仓库 `release/consumer` 中旧包不适用。

首次联调先使用只读程序，机械臂必须有独立支撑且与人员隔离。只读程序仍会发失能/查询帧，不提供承重保持。禁止向悬空、带载或正在工作的机械臂升级。运行版的外部安全链由整机提供，程序不检测实体急停或支撑是否到位。

## 首次有线烧录

1. **STM32G474 空白板**通过 J4 SWD 写入 `build/consumer-g474/consumer_g474_bootloader.bin` 到 **`0x08000000`**，再写入 `consumer_g474_no_j3.bin` 到 **`0x08008000`**。应用不能覆盖引导区。已有 OTA 元数据的板优先走配套 OTA，单独 SWD 改写应用可能与旧记录不符。旧版整片应用与新分区不兼容，先核实板上版本并备份。待验证六轴、参考位和独立保护后才能评估换用 `consumer_g474.bin`，其地址同样为 `0x08008000`。
2. **ESP32-S3**（通过 J5 UART0：按住 `BOOT/SW4`，点按 `EN/SW5`，松开 `BOOT/SW4`）：无需烧录 `identity.bin`，直接写入固件即可启动：

```powershell
python -m esptool --chip esp32s3 --port COM7 write_flash --flash_mode dio --flash_size 8MB --flash_freq 80m `
  0x0 build/wireless-g4/bootloader/bootloader.bin `
  0x8000 build/wireless-g4/partition_table/partition-table.bin `
  0x15000 build/wireless-g4/ota_data_initial.bin `
  0x20000 build/wireless-g4/linqiao_wireless.bin
```

示例中的 COM7 需换成实际端口。完成后单按 `EN/SW5` 正常启动。已部署的 ESP32 请先核实分区与回滚条件，不能直接套用空白板步骤。

## 后续无线烧录（仅限隔离的开发网络）

1. 手机或电脑连接热点 `LQ-R9F-XXXXXX`，密码 **`its_lqa6`**（也可通过 BLE 扫描 `LQ-R9F-XXXXXX` 读取已联网后的路由器 IP）。
2. 浏览器打开 **`http://192.168.4.1/`**（或路由器分配的局域网 IP），输入密码 **`its_lqa6`**，选择目标芯片（STM32G474 或 ESP32-S3）和 `.bin` 文件，点击“开始无线烧录”。
3. 或使用命令行一键烧录：

```powershell
python Wireless/esp32s3/wireless_flash.py flash stm32 build/consumer-g474/consumer_g474_no_j3.bin --password its_lqa6
python Wireless/esp32s3/wireless_flash.py flash esp32 build/wireless-g4/linqiao_wireless.bin --password its_lqa6
```

## 构建与验证

```powershell
# 构建 STM32G474 Arm-R9F 固件（含只读诊断目标）
cmake --preset consumer-g474
cmake --build --preset consumer-g474 --target consumer_g474_bootloader consumer_g474_no_j3 consumer_g474

# 可选的速度前馈对照镜像，独立构建。使用动作链不需要此镜像。
cmake --build --preset consumer-g474 --target consumer_g474_velocity

# 运行全部主机单元测试（含 GO-M8010-6 协议、混合六轴总线与 STM32 OTA 链路测试）
cmake --preset host
cmake --build --preset host
ctest --preset host --output-on-failure

# 已加载 ESP-IDF 5.4.3 的终端，工作目录为仓库根目录
Push-Location Wireless/esp32s3
idf.py -B ../../build/wireless-g4 -D IDF_TARGET=esp32s3 build
Pop-Location
```

**动作链版本配对**　使用报告 `chain=1` 的 ESP32-S3 程序和本版本 G474 运行程序。旧 G474 能接收点位命令，但正常到位时可能把瞬时偏差锁为新目标，在停留中越过 1° 后取消后续段。新版运行程序只在 10% 的 `MOVE_JOINTS` 正常完成时保留已经下发的目标。主动停止和异常仍按反馈请求保持。试验程序另启用轨迹速度前馈，两份应用共用同一地址，只能选一份。先看[固件闭环对照](ARM_R9F_TRACKING.md)。两份应用均未通过实机验收。

上机前请确认：J2/J3 宇树 GO-M8010-6 的 RS-485 电机 ID 已设为 `2` 和 `3`，总线端点按需拨通 `SW3` 120 Ω 终端电阻，电机与主控在电源配电点共地；整机实体急停与重力轴机械支撑由独立硬件保证。

[Arm-R9F 硬件接口与电机参数](../hardware/docs/CONSUMER_G474.md) · [无线接口与烧录说明](CONSUMER_WIRELESS_V1.md) · [板内链路 v2](CONSUMER_BOARD_LINK.md)
