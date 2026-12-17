# STM32G474 + ESP32-S3 手机直连版

F407 原型仅保留在 Git 历史中。两代板卡的 ESP 工程不可混用。

| 板型 | STM32 构建目标 | 能力 |
| --- | --- | --- |
| Linqiao G474 WiFi R8（无 J3） | `consumer_g474_no_j3` | 只读轮询；手机可查询状态和管理 ESP 动作库，不支持执行、保持或示教。 |
| G474 原型（带 J3） | `consumer_g474` | 实验性动作及示教代码，依赖实体许可和支撑反馈；未完成整机验收。 |

## 构建 R8

```powershell
cmake --preset consumer-g474
cmake --build --preset consumer-g474-r8
```

产物：`build/consumer-g474/consumer_g474_no_j3.bin`；此目标生成的 ELF 和 HEX 同目录。该 STM32 版本目前只适配 moteus CAN FD 参考协议，不是甲方电机协议。

ESP32-S3 配套源码在 [Wireless/esp32s3_g474](../Wireless/esp32s3_g474/README.md)。BLE 用于广播发现，数据走 Wi-Fi HTTPS；ESP 需独立的设备身份分区。每台机器的出厂配置、私钥、口令、签名材料、已构建安装包及固件二进制不包含在这次源码提交中。

[板级说明](../hardware/docs/CONSUMER_G474.md) · [板内协议](CONSUMER_G474_BOARD_LINK.md) · [无线接口](CONSUMER_G474_WIRELESS.md)
