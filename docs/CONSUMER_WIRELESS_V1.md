# 消费版无线接口与简化无线烧录（Arm-R9F）

新版无线固件大幅简化了蓝牙、Wi-Fi 与无线烧录流程：无需强制工装生成 `identity.bin`、证书指纹、二维码配对或外部 OTA 互锁线，烧录完固件上电即可使用默认密码 **`its_lqa6`** 连接并完成 ESP32-S3 与 STM32G474 双芯片无线烧录。

## BLE 与 Wi-Fi

- **直连热点（开机常开）**：上电即开启 WPA2 热点 `LQ-<deviceId>`（无工装身份时自动由 MAC 生成 `LQ-R9F-XXXXXX`），默认 Wi-Fi 密码与无线烧录密码均为 **`its_lqa6`**，设备固定地址 **`http://192.168.4.1/`**。
- **路由器 Wi-Fi（AP+STA 并存）**：可通过网页、`POST /wifi` 或 BLE GATT 配置路由器 SSID 与密码；联网后同时保留直连热点 `192.168.4.1`，不会因配错路由器锁死。
- **蓝牙 BLE（常驻广播 + GATT）**：开机即以 `LQ-<deviceId>` 广播并允许连接。自定义服务 `0000a600-6c71-4172-6d36-723966000001` 提供：
  - `...0002`（只读）：JSON 状态（`id`、AP `ssid`、`ap` IP、路由器 `ip`、`stm` 在线标志）。
  - `...0003`（写入）：JSON `{"password":"its_lqa6","ssid":"...","pass":"..."}` 配网。
- **实体按键 `PAIR`（SW2 / GPIO4）**：短按刷新广播与配对窗；**长按 ≥ 3 秒**清除已保存的路由器 Wi-Fi 并恢复默认密码 `its_lqa6`。

## 简化无线烧录与配置接口（HTTP 端口 80）

所有烧录与配网请求只需提供密码（默认 `its_lqa6`），支持以下任意一种传递方式：
- HTTP 请求头 `X-OTA-Password: its_lqa6`
- HTTP 请求头 `Authorization: Bearer its_lqa6`
- URL 查询参数 `?password=its_lqa6`

| 方法与路径 | 鉴权 | 说明 |
| --- | --- | --- |
| `GET /`、`GET /ota` | 无 | 内置中文/英文无线烧录与 Wi-Fi 配置网页（手机或电脑浏览器直接打开）。 |
| `GET /status` | 无 | 查询设备状态、热点/局域网 IP、STM32 在线与 OTA 能力。 |
| `POST /ota/stm32` | 密码 | 直接上传原始 `consumer_g474.bin`；校验向量表与 CRC32 后经 USART2 写入 G474 并自动复位生效。 |
| `POST /ota/esp32` | 密码 | 直接上传原始 `linqiao_wireless.bin`；写入 ESP32-S3 备用 A/B 槽，校验通过后切换启动槽并自动重启（启动异常由 bootloader 自动回滚）。 |
| `POST /wifi` | 密码 | JSON `{"password":"its_lqa6","ssid":"...","pass":"..."}` 配置或清空路由器 Wi-Fi。 |

### 一行命令无线烧录示例

```powershell
# 查看状态
python Wireless/esp32s3/wireless_flash.py status --host 192.168.4.1

# 无线烧录 STM32G474
python Wireless/esp32s3/wireless_flash.py flash stm32 build/consumer-g474/consumer_g474.bin --password its_lqa6

# 无线烧录 ESP32-S3
python Wireless/esp32s3/wireless_flash.py flash esp32 build/wireless-g4/linqiao_wireless.bin --password its_lqa6
```

也可直接用 `curl`：

```powershell
curl.exe -X POST -H "X-OTA-Password: its_lqa6" --data-binary "@build/consumer-g474/consumer_g474.bin" http://192.168.4.1/ota/stm32
curl.exe -X POST -H "X-OTA-Password: its_lqa6" --data-binary "@build/wireless-g4/linqiao_wireless.bin" http://192.168.4.1/ota/esp32
```

## 兼容 `/v1/*` 控制与动作库接口

保留原有 `/v1/device`、`/v1/actions`、`/v1/uploads`、`/v1/operations`、`/v1/teach/*`、`/v1/updates` 接口，全部在 HTTP 80 可直接访问（`Authorization: Bearer its_lqa6` 或工装 64 位 token 均可鉴权）；如刷入了可选的工装 `identity.bin` 证书，端口 443 HTTPS 亦同时启用。`GET /v1/device` 现在同时上报 `otaEsp: true` 与 `otaStm: true`（STM32 在线时），`POST /v1/updates` 支持激活已暂存的 `esp32` 与 `stm32` 镜像。

[板内帧与状态机](CONSUMER_BOARD_LINK.md) · [ESP32-S3 开发说明](../Wireless/esp32s3/README.md) · [Arm-R9F 硬件接口](../hardware/docs/CONSUMER_G474.md)
