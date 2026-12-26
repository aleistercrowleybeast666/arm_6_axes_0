# 消费版无线接口与简化无线烧录（Arm-R9F）

当前开发固件可不带工装身份启动。仅在隔离的测试网络使用。共享默认密码、常开热点、HTTP 和旧版 BLE 配网均不满足本项目的上市目标。先看[当前交接](ARM_R9F_HANDOFF.md)、[蓝牙控制台](ARM_R9F_BLE.md)及[空白板分区和首次安装](CONSUMER_G474_QUICKSTART.md)。升级前须可靠支撑机械臂，升级会中断保持。

## BLE 与 Wi-Fi

- **直连热点（开机常开）**：上电即开启 WPA2 热点 `LQ-<deviceId>`（无工装身份时自动由 MAC 生成 `LQ-R9F-XXXXXX`），默认 Wi-Fi 密码与无线烧录密码均为 **`its_lqa6`**，设备固定地址 **`http://192.168.4.1/`**。
- **路由器 Wi-Fi（AP+STA 并存）**：可通过网页、`POST /wifi` 或 BLE GATT 配置路由器 SSID 与密码；联网后同时保留直连热点 `192.168.4.1`，不会因配错路由器锁死。
- **蓝牙 BLE（常驻广播 + GATT）**：开机即以 `LQ-<deviceId>` 广播并允许连接。自定义服务 `0000a600-6c71-4172-6d36-723966000001` 提供：
  - `...0002`（只读）：JSON 状态（`id`、AP `ssid`、`ap` IP、路由器 `ip`、`stm` 在线标志）。
  - `...0003`（写入）：JSON `{"password":"its_lqa6","ssid":"...","pass":"..."}` 配网。
  - `...0004`、`...0005`、`...0006` 支持 BLE v1 挑战、命令和六轴状态。设备信息含 `ble:1` 时客户端才启用这组特征。
- **实体按键 `PAIR`（SW2 / GPIO4）**　连接后短按并松开可开启 120 秒 BLE 授权窗。**长按 ≥ 3 秒**会清除路由器配置并恢复默认密码。该按键不承担硬件急停功能。

## 本地控制接口

新版 `GET /status` 公开 `bleControl` 能力版本。带凭据的 `GET /robot/state` 读取模型、关节与计算的 TCP。配套 `POST /robot/return-init`、`POST /robot/move-joints` 和 `POST /robot/stop` 分别用于回位、点到点和请求停止。运动接口需模型一致。状态中的执行能力不保证控制权空闲，客户端还要检查命令结果与最新反馈。见 [Python 客户端](../tools/arm_host/arm_client.py)。

BLE 取得手动控制权期间，与 HTTP/HTTPS 共用互斥门。静态网页、`/status`、已鉴权的 `/robot/state` 和 `/robot/stop` 仍可访问，其他 API 可能返回 `409 device_busy`。不排队重放运动请求。Wi-Fi 自主任务的心跳由 ESP32 代发，手机离网不等于该任务停止。BLE 手动控制有单独的前台读取期限。

## 简化无线烧录与配置接口（HTTP 端口 80）

所有烧录与配网请求只需提供密码（默认 `its_lqa6`），支持以下任意一种传递方式：
- HTTP 请求头 `X-OTA-Password: its_lqa6`
- HTTP 请求头 `Authorization: Bearer its_lqa6`
- 历史版本还兼容 URL 查询参数。不要在实际 URL、截图、日志或共享的命令历史里写入真实口令。请求头也不能为明文 HTTP 提供保密性。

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

保留协议不代表机械模型兼容。旧编辑器模型 `6683cdeb` 的动作不可用于新模型 `4425ba64`。只有单独验证过的编辑器模型编号和指纹才能成对写入工装配置。没有匹配指纹时不要给旧编辑器开通新模型。

保留原有 `/v1/device`、`/v1/actions`、`/v1/uploads`、`/v1/operations`、`/v1/teach/*`、`/v1/updates` 接口，全部在 HTTP 80 可直接访问（`Authorization: Bearer its_lqa6` 或工装 64 位 token 均可鉴权）；如刷入了可选的工装 `identity.bin` 证书，端口 443 HTTPS 亦同时启用。`GET /v1/device` 现在同时上报 `otaEsp: true` 与 `otaStm: true`（STM32 在线时），`POST /v1/updates` 支持激活已暂存的 `esp32` 与 `stm32` 镜像。

[板内帧与状态机](CONSUMER_BOARD_LINK.md) · [ESP32-S3 开发说明](../Wireless/esp32s3/README.md) · [Arm-R9F 硬件接口](../hardware/docs/CONSUMER_G474.md)
