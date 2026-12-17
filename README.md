# Linqiao 六轴机械臂控制固件

当前主线是 **STM32G474 + ESP32-S3 手机直连版**。拯救者和 CF33 可使用同一仓库。

- **R8 无 J3 板：**构建 `cmake --preset consumer-g474`，再运行 `cmake --build --preset consumer-g474-r8`。这版只轮询 CAN FD，不执行运动或示教。
- **带 J3 的 G474 原型：**同一次配置后，运行 `cmake --build --preset consumer-g474`。运动和示教需实体许可及支撑反馈，未做整机验证。
- **ESP32-S3：**见 [配套工程](Wireless/esp32s3_g474/README.md)。BLE 用于发现，数据走 Wi-Fi。
- **旧 STM32F407：**已从当前源码树移除，可在 [最后的 F407 提交](https://github.com/aleistercrowleybeast666/arm_6_axes_0/commit/beba4b20ee1451ce6ef338ff484e9d0829c54dfd) 找回。

[构建和板型说明](docs/CONSUMER_G474_QUICKSTART.md) · [板级接口](hardware/docs/CONSUMER_G474.md)
