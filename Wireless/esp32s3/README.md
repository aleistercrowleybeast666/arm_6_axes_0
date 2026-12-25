# 麟巧 ESP32-S3 无线固件（Arm-R9F）

## 构建

ESP-IDF 基线为 v5.4.3，适配 **Arm-R9F** 板载 `ESP32-S3-MINI-1-N8`（8 MiB Flash）：
- `GPIO4`：`SW2` 配对/长按复位键（低有效）
- `GPIO17`：板内 UART TX → G474 `PA3`
- `GPIO18`：板内 UART RX ← G474 `PA2`
- `GPIO15`：预留 SPI3 `LINK_RDY`（当前保持低电平空闲）
- 默认热点密码与无线烧录密码：`its_lqa6`（可在 `menuconfig -> Linqiao wireless board` 修改）

在已加载 ESP-IDF 的终端从本目录执行：

```powershell
idf.py set-target esp32s3
idf.py build
```

或在本仓库根目录直接执行 `powershell -ExecutionPolicy Bypass -File build/build-esp.ps1`。

## 开箱即用（免工装身份分区）

无需再先跑 `provision.py` 或烧录 `identity.bin`：
1. 首次通过 J5 UART0 烧录 `bootloader.bin`、`partition-table.bin`、`ota_data_initial.bin` 与 `linqiao_wireless.bin` 后，上电即自动运行。
2. ESP32-S3 自动开启直连 Wi-Fi 热点 `LQ-R9F-XXXXXX`（密码 **`its_lqa6`**，IP **`192.168.4.1`**），同时开启可连接 BLE 广播 `LQ-R9F-XXXXXX`（GATT 服务可读取当前 IP / STM32 状态并下发路由器 Wi-Fi）。
3. 浏览器打开 **`http://192.168.4.1/`**，输入密码 **`its_lqa6`** 即可一键无线烧录 **STM32G474（`consumer_g474.bin`）** 或 **ESP32-S3（`linqiao_wireless.bin`）**，或配置连接路由器 Wi-Fi（AP+STA 并存，不会断掉直连热点）。
4. 也可使用命令行工具 `wireless_flash.py`：

```powershell
python wireless_flash.py status --host 192.168.4.1
python wireless_flash.py flash stm32 ../../build/consumer-g474/consumer_g474.bin --password its_lqa6
python wireless_flash.py flash esp32 ../../build/wireless-g4/linqiao_wireless.bin --password its_lqa6
python wireless_flash.py wifi "RouterSSID" "RouterPass" --password its_lqa6
```

5. 长按板载 `PAIR` 键（SW2 / GPIO4）≥ 3 秒，可清除已保存的路由器 Wi-Fi 并将密码恢复为默认 `its_lqa6`。
6. 若设备仍刷入了旧版 `identity.bin`（含自签 TLS 证书与随机 token），固件会自动兼容加载并同时启动端口 443 HTTPS 服务。

## 安全与回滚保护

- **运动互斥**：机械臂正在回放或示教时，拒绝 ESP32 与 STM32 无线烧录请求（HTTP 409 `device_busy`）。
- **ESP32-S3 回滚**：保留 `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`，新固件启动后只有网络和 HTTP 服务全部就绪才标记有效，否则 bootloader 自动回滚到上一个可用槽位。
- **STM32G474 校验**：ESP32 端先校验 STM32G474 向量表（SRAM 初始栈指针与 Bank 1 Thumb 复位向量）和完整大小，再经 USART2 传至 G474 Bank 2 暂存区并做整包 IEEE CRC32 校验，全部通过后才执行 SRAM 拷贝并复位。如拷贝瞬间断电，可通过 J4 SWD 重新烧录 `0x08000000` 恢复。

详见 [无线接口与烧录说明](../../docs/CONSUMER_WIRELESS_V1.md) · [板内链路 v2](../../docs/CONSUMER_BOARD_LINK.md) · [Arm-R9F 硬件接口](../../hardware/docs/CONSUMER_G474.md)。
