# 麟巧 ESP32-S3 无线固件（Arm-R9F）

当前 SRA 1.4 开发版增加[独立 BLE 监测、单步点动和回位](../../docs/ARM_R9F_BLE.md)。请先读[首次烧录与只读验证](../../docs/CONSUMER_G474_QUICKSTART.md)。仅在隔离测试网络使用，操作前要有独立支撑和保护。应用中的停止仅是软件请求。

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

如需把文件输出到本仓库交付路径，从本目录运行 `idf.py -B ../../build/wireless-g4 -D IDF_TARGET=esp32s3 build`。本地 `build/` 下的工具链初始化脚本未跟踪，其他电脑需先按 ESP-IDF 方式加载环境。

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
- **STM32G474 校验**　向量表、大小和 CRC32 检查通过后，应用提交 Bank 2 暂存镜像的待安装记录，复位后由常驻引导程序安装。J4 SWD 恢复时引导程序在 `0x08000000`，应用在 `0x08008000`，必须核对已有元数据。此流程还需实板断电回归。

详见 [无线接口与烧录说明](../../docs/CONSUMER_WIRELESS_V1.md) · [板内链路 v2](../../docs/CONSUMER_BOARD_LINK.md) · [Arm-R9F 硬件接口](../../hardware/docs/CONSUMER_G474.md)。
