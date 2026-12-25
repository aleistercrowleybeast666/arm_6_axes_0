# 手机直连版的使用和首次装机（Arm-R9F）

新版 **Arm-R9F** 控制器由 STM32G474RET6 和 ESP32-S3-MINI-1-N8（8 MiB Flash）组成。G474 通过 FDCAN1 控制 J1/J4/J5/J6（moteus，ID 1/4/5/6），通过 USART3 4 Mbit/s RS-485 控制 J2/J3（宇树 **GO-M8010-6**，ID 2/3，减速比 6.33:1）。ESP32-S3 上电即提供直连 Wi-Fi 热点、BLE 广播/配网以及密码保护（默认 **`its_lqa6`**）的双芯片无线烧录。

## 首次有线烧录

1. **STM32G474**（通过 J4 SWD，控制板由 J1 24 V 独立供电）：将 `build/consumer-g474/consumer_g474.bin` 写入 `0x08000000`。
2. **ESP32-S3**（通过 J5 UART0：按住 `BOOT/SW4`，点按 `EN/SW5`，松开 `BOOT/SW4`）：无需烧录 `identity.bin`，直接写入固件即可启动：

```powershell
python -m esptool --chip esp32s3 --port COM7 write_flash --flash_mode dio --flash_size 8MB --flash_freq 80m ^
  0x0 build/wireless-g4/bootloader/bootloader.bin ^
  0x8000 build/wireless-g4/partition_table/partition-table.bin ^
  0x15000 build/wireless-g4/ota_data_initial.bin ^
  0x20000 build/wireless-g4/linqiao_wireless.bin
```

完成后单按 `EN/SW5` 正常启动。

## 后续无线烧录（只需密码 `its_lqa6`）

1. 手机或电脑连接热点 `LQ-R9F-XXXXXX`，密码 **`its_lqa6`**（也可通过 BLE 扫描 `LQ-R9F-XXXXXX` 读取已联网后的路由器 IP）。
2. 浏览器打开 **`http://192.168.4.1/`**（或路由器分配的局域网 IP），输入密码 **`its_lqa6`**，选择目标芯片（STM32G474 或 ESP32-S3）和 `.bin` 文件，点击“开始无线烧录”。
3. 或使用命令行一键烧录：

```powershell
python Wireless/esp32s3/wireless_flash.py flash stm32 build/consumer-g474/consumer_g474.bin --password its_lqa6
python Wireless/esp32s3/wireless_flash.py flash esp32 build/wireless-g4/linqiao_wireless.bin --password its_lqa6
```

## 构建与验证

```powershell
# 构建 STM32G474 Arm-R9F 固件（含只读诊断目标）
cmake --preset consumer-g474
cmake --build --preset consumer-g474 --target consumer_g474 consumer_g474_no_j3

# 运行全部主机单元测试（含 GO-M8010-6 协议、混合六轴总线与 STM32 OTA 链路测试）
cmake --preset host
cmake --build --preset host
ctest --preset host --output-on-failure

# 构建 ESP32-S3 无线固件
powershell -ExecutionPolicy Bypass -File build/build-esp.ps1
```

上机前请确认：J2/J3 宇树 GO-M8010-6 的 RS-485 电机 ID 已设为 `2` 和 `3`，总线端点按需拨通 `SW3` 120 Ω 终端电阻，电机与主控在电源配电点共地；整机实体急停与重力轴机械支撑由独立硬件保证。

[Arm-R9F 硬件接口与电机参数](../hardware/docs/CONSUMER_G474.md) · [无线接口与烧录说明](CONSUMER_WIRELESS_V1.md) · [板内链路 v2](CONSUMER_BOARD_LINK.md)
