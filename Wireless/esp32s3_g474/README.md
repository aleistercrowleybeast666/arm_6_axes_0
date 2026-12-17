# 麟巧 ESP32-S3 无线固件

## 构建

ESP-IDF 基线为 v5.4.3。应用与 STM32 固件独立构建，并复用仓库内 A6TR 格式和机械几何源文件。当前开发分区要求 ESP32-S3 模组配 8 MiB Flash。G474 默认配置使用 GPIO4 配对、GPIO17 TX、GPIO18 RX。首次装机需要写入每机身份。OTA 互锁 GPIO 默认未配置。没有默认账户或共享密钥。

在已加载 ESP-IDF 的终端从本目录执行：

```powershell
idf.py set-target esp32s3
idf.py build
```

签名 OTA 配置使用单独的构建目录和 SDK 配置：

```powershell
idf.py -B build/signed -D SDKCONFIG=sdkconfig.signed.local -D 'SDKCONFIG_DEFAULTS=sdkconfig.defaults;sdkconfig.signed.defaults' build
```

签名配置产出待签名应用。由受控工装或发布系统使用同一受信 RSA-3072 发布密钥和 Espressif Secure Boot v2 签名格式离线签名初装和更新应用。应用端通过当前运行图像内的信任材料验证更新，签名密钥不进仓库。此开发配置使用更新时的软件验签，量产的硬件 Secure Boot、Flash 和 NVS 密钥保护、恢复和密钥轮换需按实际器件单独定版。[Espressif 签名文档](https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32s3/security/secure-boot-v2.html#signed-app-verification-without-hardware-secure-boot)

## 工装身份和配对

工装为每台设备在独立的 `identity` NVS 分区提供 `factory` namespace。按 `factory_nvs.csv.example` 填写本地工装清单，用 `python -m esp_idf_nvs_partition_gen generate factory_nvs.csv identity.bin 0x6000` 生成分区镜像。生产 TLS 证书和私钥、密码与 token 均由工装管理，工装身份分区与运行态 NVS 分开。直连证书应涵盖 `192.168.4.1`；启用 LAN 时还应涵盖实际访问端点。

- `device_id` 为 1–22 字符，字符集为字母、数字、下划线和连字符。
- `token` 为每台独立生成的 32 随机字节的小写十六进制。HTTPS 请求以 Bearer 方式带 token。
- `ap_pass` 为与 token 独立的随机 Wi-Fi 密码，20–63 字符。
- `tls_cert` 和 `tls_key` 为设备专有匹配 PEM。二维码字段 `tlsSha256` 用服务器叶证书 DER 字节计算 SHA-256。
- LAN 可选 NVS 字符串 `sta_ssid`、`sta_pass`。该版本经工装写入 LAN 凭据。

二维码使用 `v: 1`、`deviceId`、`ssid: "LQ-<deviceId>"`、`passphrase`、`baseUrl: "https://192.168.4.1"`、`tlsSha256`、`token`。通过项目配置指定已核对的低有效配对 GPIO。上电时若按住该键，需释放再按。新按下打开 120 秒窗口，ESP32-S3 开启同名 WPA2/WPA3 直连热点并发送同名 BLE 广播。BLE 仅供手机发现，身份由 TLS 证书指纹、Bearer token 和设备 ID 核对。首次经认证的 `GET /v1/device` 只在该窗口登记。已经登记且没有 LAN 配置时，普通上电会自动恢复直连热点。已登记设备正常唤醒时保持低频设备名广播。家用局域网通过已配置的 STA 连接，参考当前真实路由器地址和证书 SAN。深睡、BLE 鉴权唤醒和实际待机功耗待样板验证。

板上 UART 为 115200 8N1，按[板内协议 v2](../../docs/CONSUMER_G474_BOARD_LINK.md)处理状态、动作装载、启动、停止、录制及回读。G474 版的每机工装生成、接线及使用见[首次装机](../../docs/CONSUMER_G474_QUICKSTART.md)。

## 存储与双芯片升级

- 动作使用 `A6TR v1` 的 `.bin` 文件。提交端验证长度、SHA-256、A6TR 头、编译基线模型 ID 和负载 CRC，暂存四个动作与一个原子替换备用槽。起传要求轨迹模型 ID 匹配 ESP 编译基线，并与任一新鲜 STM32 型号报告一致。动作记录更新与写数据分离，掉电时未提交的文件不加入清单。运动限值、轨迹可执行性和实际机械标定留给 STM32 侧确认。
- 上传由 HTTPS 会话共用一个有界工作区。单段最大 1024 字节，查询偏移可处理同次上电会话的网络重连，重发完全相同的已收到数据不再写入。掉电后未提交的上传需重传。
- ESP32 固件使用 OTA A/B，上传写入备用槽，SHA-256、ESP-IDF 签名、项目标识都通过后，提交仅报告 `staged`。升级申请用 `POST /v1/updates`，正文为 `{"kind":"esp32","id":"<已暂存图像ID>","confirm":true}`。只有启用签名 OTA 且已配置独立机械动力互锁反馈时才具备切换能力，确认时、重启等待后和实际重启前均读取互锁，解除时恢复当前启动槽并取消重启。HTTP 202 `rebooting` 表示选择已写入并请求重启；首启需验证工装身份、分区、无线初始化、HTTPS 与互锁反馈，之后由 ESP-IDF 标记运行槽有效；自检失败请求回滚。
- STM32 镜像落单独的 1 MiB 暂存区，ESP 只核长度和 SHA-256。设备能力用 otaStmStage 表示可暂存，otaStm 表示可安装。对 STM32 的升级申请返回 409 `stm_bootloader_unconfirmed`。真实 bootloader 目标/版本校验、签名验证、板内传输、断点恢复与最终启动确认需已确定的 STM32 实现。
- 签名、GPIO 信号、BLE/Wi-Fi 配对、带负载的互锁安全链、写入掉电行为和 A/B 回滚都需要板上验收。互锁输入必须来自可以跨控制器复位保持锁存的独立动力切断电气回路，反馈丢失即闭锁。配对键不承担该职责。

SDK 参考资料见 [HTTPS Server](https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32/api-reference/protocols/esp_https_server.html)、[ESP32-S3 OTA](https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32s3/api-reference/system/ota.html) 和 [NVS 工装生成工具](https://docs.espressif.com/projects/esp-idf/en/v5.4.3/esp32s3/api-reference/storage/nvs_partition_gen.html)。
