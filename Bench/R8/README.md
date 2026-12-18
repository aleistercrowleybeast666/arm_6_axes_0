# 麟巧 R8 单板无线测试

本地分支 `codex/r8-wireless-bench` 基于 `0e35065`。本目录独立构建。仓库原有 CMake 预设仍然生成原版程序。测试板为 STM32G474RET6 和 ESP32-S3-MINI-1-N8。设备校验绑定本板 UID 与 ESP MAC，勿用于其他板。

## 在本机复测

从本目录打开 PowerShell。主机连接 ITS，ESP 作为 STA 加入相同的 2.4 GHz 网络。若 DHCP 地址改变，给 wifi.py 加 `--ip 地址`。按设备证书指纹校验 TLS，使用每次会话的随机数和 HMAC 验证请求。端口 8443 使用专用测试协议，不能直接用原版手机 HTTPS 接口访问。

```powershell
$py = 'D:\STM32_PROJECT\LinQiao_Bringup\.venv\Scripts\python.exe'
& $py tools/wifi.py status
& $py tools/ble.py status
& $py tools/sample.py
& $py tools/wifi.py bad-path build/sample.a6tr
& $py tools/wifi.py path build/sample.a6tr
& $py tools/wifi.py read build/back.a6tr
Get-FileHash build/sample.a6tr,build/back.a6tr
```

发送的 A6TR 只在 STM32 RAM 中保存。有效轨迹进入 READY，供比对并读回。复位会丢失。此接口没有轨迹执行、示教或通用串口转发命令。坏包测试会替换上一次暂存的轨迹。

## 本地构建

先在仓库根目录运行 `cmake --preset consumer-g474` 下载固定版本的 G4 头文件和 HAL。需要 CMake、Ninja、Arm GNU 工具链和 Git。Python 依赖为 cryptography、bleak 和 pyserial。工具使用本机 Windows 用户的 DPAPI 文件与工装证书。后者由仓库的 provision.py 生成。禁止将用户密钥目录、配网文件或证书私钥纳入 Git。

`tools/build_g474.py` 导出指定的 Git 基线，在 build/g474-src 内接入本目录的更新和 CAN 测试源文件。依赖 Monocypher 4.0.3（见 third_party/monocypher/LICENCE.md）。首次安装的 boot 位于 0x08000000，A 和 B 向量表分别位于 0x08008800、0x08040800，签名头占向量表之前的 96 字节。打包上限 36864 字节。首装仅对原检测镜像使用 stm/bootstrap.cfg。已安装板无需重复运行。

下面的示例仅适用于 B 区运行 v2 且电机未使能时。先用 status 核实当前版本。更新必须使用对侧分区及更高的版本号。安装前不要中断电源。readback.py 仅用于台架核查，需 SWD，短时间暂停 CPU 后恢复。

```powershell
& $py tools/build_g474.py A3
& $py tools/wifi.py negative build/A3.lqr8
& $py tools/wifi.py verify build/A3.lqr8
& $py tools/wifi.py install build/A3.lqr8
& $py tools/readback.py build/A3.lqr8
```

G474 在 RAM 中收齐数据，检查签名、设备、版本、地址、电压和向量，再写对侧分区，最后写签名。启动时在有效镜像中选择版本号最高的一份。没有实现新应用自检失败后的自动回滚。没有改写选项字节或 eFuse。升级启动器仍需 SWD。

## 配网和电机

板上运行 MicroPython 测试程序。tools/serial_esp.py 用 COM5 维护脚本。板端 sta.dat 保存测试网络口令，未加密，脚本中的 SSID 固定为 ITS。不要打印文件内容。手机 BLE 配网尚未接入。仓库的 ESP-IDF 应用在 Wireless/esp32s3_g474 下，与此测试程序分开。

J2 的 1 脚 CAN_L、2 脚 CAN_H。CyberGear 按[电机说明书第 4 章](https://roboticscv.com/wp-content/uploads/pdf/CyberGear%E5%BE%AE%E7%94%B5%E6%9C%BA%E4%BD%BF%E7%94%A8%E8%AF%B4%E6%98%8E%E4%B9%A6.pdf#page=21)使用经典 CAN 1 Mbit/s 和 29 位扩展帧。单机连接后运行 `& $py tools/wifi.py probe` 查询设备。版本 2 上电不发送 CAN 帧，查询只发类型 0，不使能、不改 ID、不写零点。
