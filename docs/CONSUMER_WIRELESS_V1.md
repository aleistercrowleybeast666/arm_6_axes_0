# 消费版无线接口 v1

消费端先在机身执行一次实体配对，再扫描包装上的配对码。应用发现和记住设备，自动尝试恢复连接。消费者在设备端保存动作，随后单独确认启动。后台重连只查询设备和已有操作状态。

## BLE 与 Wi-Fi

| 阶段 | 过程 |
| --- | --- |
| 首次认领 | ESP32-S3 在实体配对窗口广播 `LQ-<deviceId>`，并提供同名的每机 WPA2 热点。蓝牙广播只包含公开设备名。Android 用设备名辅助发现，系统可要求批准加入网络。 |
| 局域网 | 工装可配置设备的 STA 凭据。客户端使用配对码中的 HTTPS 地址连接，设备端证书指纹在直连和局域网保持一致。 |
| 会话恢复 | 已认领且未配 LAN 的设备上电后恢复直连热点。客户端按记录访问 HTTPS，核对设备 ID 和 v1 协议。Windows 可重用系统 Wi-Fi 配置，Android 可在前台发现已批准的热点后请求系统恢复连接。断线后按操作 ID 查询，不自动重发起动、点动或更新请求。 |
| 休眠 | 深睡、BLE 鉴权唤醒及整机待机功耗仍需板级实现和测量。 |

配对码为 JSON 对象，包含 `v:1`、`deviceId`、`ssid`、`passphrase`、`baseUrl`、`tlsSha256`、`token`。直连通常使用 `https://192.168.4.1`。原型使用工装写入的每机证书、32 字节随机令牌及独立 Wi-Fi 口令。配对码中的指纹是服务器叶证书 DER 的 SHA-256，每次请求先校验证书再发送令牌。设备按 `Authorization: Bearer <token>` 鉴权。客户端使用系统密钥存储。凭据轮换和多客户端所有权交接是量产验收项。

## HTTPS 接口

JSON 请求和响应使用 UTF-8。拒绝时返回 HTTP 状态码和 `{"error":{"code":"…"}}`。可用能力以设备的实际报告为准。

| 方法与路径 | 请求与响应 |
| --- | --- |
| `GET /v1/device` | `protocol`、`deviceId`、`kind`、`modelId`、`ready`、`developerAllowed` 和 `capabilities`。能力键为 `upload`、`execute`、`developer`、`otaEsp`、`otaStmStage`、`otaStm`。已确认的 Studio 模型可额外报告 `editorModelSha256` 和 `periodUs`，用于按匹配的模型和节拍准备 A6TR。 |
| `GET /v1/actions` | 已提交动作列表 `actions`，包含 `id`、`name`、`bytes`、`sha256`。列表中的动作仍需执行时的设备侧检查。 |
| `POST /v1/uploads` | `kind` 为 `action`、`esp32` 或 `stm32`，另传 `id,name,bytes,sha256,modelId`。返回 `uploadId,nextOffset`。 |
| `PUT /v1/uploads/{id}` | 发送 `offset,data`，其中 `data` 是最多 1024 字节的标准 Base64。返回已接收的 `nextOffset`。 |
| `GET /v1/uploads/{id}` | 查询 `nextOffset`，用于同次上电期间的重连续传。 |
| `POST /v1/uploads/{id}/commit` | 全件长度与摘要验证后返回 `id,state`。动作是 `stored`，通过对应检查的固件是 `staged`。 |
| `POST /v1/operations` | 单独提交 `operationId,actionId` 请求启动。重用同一 ID 必须引用同一动作。 |
| `GET /v1/operations/{id}` | 查询进度与 `stopConfirmed`。状态为 accepted、running、stopping、completed、stopped 或 fault。 |
| `POST /v1/operations/{id}/stop` | 请求停止指定操作，查询设备确认结果。 |
| `POST /v1/developer/lease` | 指定 `motorId`，通过设备侧实体许可与隔离检查后发放 `leaseId,expiresInMs`。 |
| `POST /v1/developer/pid`、`/jog`、`/stop` | 使用独占租约。PID 参数是 `position` 和 `velocity` 两组 `kp,ki,kd`。点动要求带符号的 `speedDegS` 和 `durationMs`。设备限幅和超时独立执行。 |
| `POST /v1/updates` | 对已暂存的镜像提交 `kind,id,confirm:true`。确认激活与镜像上传分开。 |

动作采用 A6TR v1。核对完整文件 SHA-256、头和负载 CRC、模型 ID、时标及长度；经 STM32 校验实机标定、限位、首点邻域和电机状态后才能启动。当前 ESP 可以在获得匹配模型后暂存动作；板内动作数据交接和真实电机适配仍待接入，设备端如实报告执行与调试能力关闭。

## 板载升级

- **ESP32-S3**。经认证的本地 HTTPS 上传，使用 ESP-IDF 的签名校验与 A/B 槽。只有板级独立动力互锁反馈有效才可请求切换。新槽启动开展自检，失败由 bootloader 回滚。量产前须验证公钥配置、独立互锁跨重启保持、供电跌落、签名错误、版本降级策略和回滚事件上报。
- **STM32**。ESP 可保存待更新的镜像。STM32 应在可信 bootloader 内再次验证签名、目标和版本，保护恢复路径，并在确认运动安全后接管。F407 的应用区升级与掉电恢复须固定 Flash 布局及工装恢复路径。当前 OTA 安全状态机及板内协议已就位，真实写入适配器保持关闭。
- 独立实体急停和重力轴保持属于硬件安全链。Wi-Fi、BLE、CAN 反馈以及应用中的停止按钮各自提供状态或命令通道。

[板内帧与状态机](CONSUMER_BOARD_LINK.md) · [ESP32-S3 开发说明](../Wireless/esp32s3/README.md) · [ESP-IDF OTA](https://docs.espressif.com/projects/esp-idf/en/release-v5.5/esp32s3/api-reference/system/ota.html)
