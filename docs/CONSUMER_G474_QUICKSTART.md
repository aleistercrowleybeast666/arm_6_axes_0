# 手机直连版的使用和首次装机

新版控制器由 STM32G474RET6 和带 8 MiB Flash 的 ESP32-S3 组成。G474 负责六个 CAN FD 关节，ESP 保存动作并给手机提供加密热点和 HTTPS 接口。安装包和固件在 [release/consumer](../release/consumer/)。原 F407 的 EIDE、DWIN 和 CyberGear 工程仍对应旧板。

## 在手机上画动作

1. 安装 `LinqiaoArmControl-android.apk`。首次使用按机身配对键，在 App 的设备页扫描该机二维码，或粘贴工装生成的 `pairing.json`。同意 Android 加入 `LQ-<设备编号>` 热点的请求。之后可在无路由器、无互联网时连接。
2. 进入 Studio，选与设备匹配的模型，在工作平面绘制末端路径并预览。首次装机提供本仓 CAD 版模型。设备以模型指纹核对 Studio 导出的关节轨迹。
3. 在 Studio 将动作送至设备页，确认动作名并下载。手机显示保存成功后，动作已经写入机械臂上的 Flash。设备动作库可保存四个动作，存满后可删除指定动作。
4. 将机械臂摆到动作首点，各轴允许偏差 1°。在设备动作库选中动作，点启动并确认。运行时由 G474 本地插值，手机可以查询或停止。重新连接只恢复状态查询。复位后须重新启动动作。

## 拖动末端录制

先让机构的配重或独立支撑承住重力轴，并使实体运动许可和示教支撑反馈有效。在动作页开始示教后，手扶末端拖动机械臂。G474 以 40 ms 节拍记录六个关节实际角度。点结束并保存后，机械臂进入保持，ESP 把动作写入同一动作库。取消会舍弃本次录制。

每次最多 2048 个采样点，40 ms 节拍对应首末点间最长 81.88 秒。达到上限后控制器结束采集并请求保持，仍需在手机上保存。录制时动作过快可以保存原始样本，回放前会重新检查位置、速度和加速度。重放从录制首姿开始。

## 首次装机

- G474 用 SWD 从 `0x08000000` 写入 `consumer_g474.bin`。8 MHz HSE；FDCAN1 的 PA12/PA11 分别接 CAN FD 收发器的 TXD/RXD。新板没有 HX711 接口或外置 ADC 启动依赖。将来增加 CAN FD 传感器需为其分配独立标识与帧格式。[G474 板级说明](../hardware/docs/CONSUMER_G474.md)
- ESP32-S3 的 GPIO17（TX）、GPIO18（RX）分别接 G474 的 PA3（RX）、PA2（TX），3.3 V 电平并共地。ESP GPIO4 连接低有效实体配对键。G474 的 PB0、PB1 分别接运动许可、支撑许可反馈。
- 在 ESP-IDF v5.4.3 环境下按下列步骤创建每台设备的身份文件。输出目录须为新目录。脚本会生成独立 Wi-Fi 口令、TLS 证书和私钥、令牌、配对信息与 24 KiB 身份分区。将 `pairing.json` 或 `pairing.png` 交给设备使用者，工装目录内含私钥，按设备隔离保管。需要直接生成二维码图片时先安装 `qrcode[pil]`。

```powershell
python Wireless/esp32s3/provision.py Arm001 D:/private/Arm001
```

首次装机从发布目录运行以下命令，将 `COM7` 改为 ESP 下载口。以下分区偏移与 8 MiB 版本对应；已有设备的身份分区与已存动作应保留。

```powershell
cd release/consumer
python -m esptool --chip esp32s3 --port COM7 write_flash --flash_mode dio --flash_size 8MB --flash_freq 80m 0x0 esp-bootloader.bin 0x8000 esp-partitions.bin 0xf000 D:/private/Arm001/identity.bin 0x15000 esp-otadata.bin 0x20000 esp-wireless.bin
```

## 构建与验证

```powershell
cmake --preset consumer-g474
cmake --build --preset consumer-g474
cmake --preset host
cmake --build --preset host
ctest --preset host --output-on-failure
```

ESP 工程位于 `Wireless/esp32s3`，在 ESP-IDF v5.4.3 环境下运行 `idf.py set-target esp32s3` 和 `idf.py build`。Android 源码沿用本机原消费版工程 `D:/python_software/ArmControlConsumer`，构建入口为其中的 `tools/build-android.ps1`。本次 APK 使用本机开发签名，支持 Android 10 及以上。[手机端完整构建源码](../release/consumer/android-source.zip) · [发布文件 SHA-256](../release/consumer/SHA256SUMS.txt)

软件验证通过 53 项固件主机测试和 8 项消费端测试。触控界面绘制的一条 7.72 秒轨迹生成了 194 帧 A6TR，将同一文件分块装入实际 G474 运动代码，用模拟关节反馈运行至结束，末帧六轴位置吻合。无线与 STM32 固件已分别用 ESP-IDF 和 Arm GCC 交叉编译，APK 已验证 v3 签名和对齐。

板级驱动目前适配 mjbots moteus 协议，节点 1–6 对应 J1–J6。装机时需核对驱动器型号、输出轴编码器方向与零位、减速比、失联保持策略、实体急停和掉电支撑。所附 Studio 模型为仓库的 CAD 几何及软限位。本次验证覆盖软件和生成物；现场机械标定、手感、实际停止距离、整机承载能力与射频表现需随样机验收。

[手机接口与持久化](CONSUMER_WIRELESS_V1.md) · [板内通信](CONSUMER_BOARD_LINK.md)
