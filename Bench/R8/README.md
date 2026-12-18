# 麟巧 R8 单板无线测试

本地分支 `codex/r8-wireless-bench` 基于 `0e35065`。本目录独立构建。仓库原有 CMake 预设仍然生成原版程序。测试板为 STM32G474RET6 和 ESP32-S3-MINI-1-N8。设备校验绑定本板 UID 与 ESP MAC，勿用于其他板。

## 离线仿真

[CyberGear 单电机 Simulink 模型](model/README.md) 可独立使用，无需板卡或电机。[空载调参记录](TUNING.md) 包含两台样机对照和峰值数据。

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

下面的示例仅适用于 A 区运行 v5 且电机未使能时。先用 status 核实当前版本。更新必须使用对侧分区及更高的版本号。安装前不要中断电源。readback.py 仅用于台架核查，需 SWD，短时间暂停 CPU 后恢复。

```powershell
& $py tools/build_g474.py B6
& $py tools/wifi.py negative build/B6.lqr8
& $py tools/wifi.py verify build/B6.lqr8
& $py tools/wifi.py install build/B6.lqr8
& $py tools/readback.py build/B6.lqr8
```

G474 在 RAM 中收齐数据，检查签名、设备、版本、地址、电压和向量，再写对侧分区，最后写签名。启动时在有效镜像中选择版本号最高的一份。没有实现新应用自检失败后的自动回滚。没有改写选项字节或 eFuse。升级启动器仍需 SWD。

## 配网和电机

板上运行 MicroPython 测试程序。tools/serial_esp.py 用 COM5 维护脚本。板端 sta.dat 保存测试网络口令，未加密，脚本中的 SSID 固定为 ITS。不要打印文件内容。手机 BLE 配网尚未接入。仓库的 ESP-IDF 应用在 Wireless/esp32s3_g474 下，与此测试程序分开。

J2 的 1 脚 CAN_L、2 脚 CAN_H。CyberGear 按[电机说明书第 4 章](https://roboticscv.com/wp-content/uploads/pdf/CyberGear%E5%BE%AE%E7%94%B5%E6%9C%BA%E4%BD%BF%E7%94%A8%E8%AF%B4%E6%98%8E%E4%B9%A6.pdf#page=21)使用经典 CAN 1 Mbit/s 和 29 位扩展帧。单机连接后运行 `& $py tools/wifi.py probe` 查询设备。版本 2 上电不发送 CAN 帧，查询只发类型 0，不使能、不改 ID、不写零点。

## 2026-12-17 台架实测

- 首装使用 DAPLink。修正了轮询模式下要求 EOP 必须置位的问题，保留错误位、逐页擦除读回和逐双字写入校验。通过 ITS 从 A1 更新至 B2 并重启，独立 SWD 读回 29,624 字节与签名包完全相同。之后继续无线更新至 A3、B4、A5。当前运行 A5，B4 保留在另一分区。坏签名拒绝测试在首次安装 B2 前进行。
- B2 上完成 128 点 A6TR 传输和回读，1,576 字节，SHA-256 为 febdd50b9d3353d768469776e34f3bc4c5a01c7e4aa972a7aee5f1b46a1d81a8。故意破坏 CRC 的轨迹被拒绝。未执行轨迹。
- A5 的 FDCAN1 上电先进行内部回环，实测 16/16。正常模式只在收到认证查询后发出类型 0 身份查询与类型 17 参数读取。按本次发送结果判断有无 ACK，避免此前断电留下的错误计数中断有效扫描。PA11 与 PA12 的采样用于辅助诊断，不能代替外部差分波形测量。
- 重新接好供电后，两轮各 10 次查询均读到 CyberGear ID 5，同一 UID。共 140 次寄存器读取，收发错误计数均为零。两组母线读数分别约 23.435 V 与 23.422 V，位置约 −1.203 rad，Iq 读数为 0 A。未发送使能、设零、改 ID、参数写入或运动控制帧。尚未验收实际转动。
- 本机复测命令为 `& $py tools/check_can.py --id 5 --count 10`。日志保存在本机 build/logs 下，can-id5-v4.txt、can-id5-v5.txt、probe-A5.txt 和 install-A5.txt 可核查。程序和日志不包含 ITS 密码。
## 单次电流测试 B6

启用可选的单轴测试配置才会编译 stm/pulse.inc。默认构建保留只读 CAN。测试控制报文沿用 ESP 的带认证分包通道，使用独立的 160 字节指令格式和签名，绑定本次上电、短期有效的查询时间戳、固件版本和电机 UID。该报文不会写入 Flash，普通固件升级、查询和轨迹不会发起电机运动。常规执行和示教通道保持锁定。静止检查与 TIM6 干跑检查通过后，单次指令由 STM32 执行并失能。硬件定时器只能通过 CAN 发出停止请求，不能代替独立断电措施。指令失去回复时只查询回执，不重发。

2026-12-17，隔离空载 ID 5。使用蓝牙完成 B6 升级，Wi-Fi 发出一次正向 Iq 指令。额定电流 6.5 A 的一半为 3.25 A，指令持续 2,000 ms。495 组采样中滤波 Iq 峰值 2.274 A，速度峰值 29.538 rad/s。末次驱动中采样位移 54.265 rad，失能后有滑行，最终总位移约 61.382 rad。失能回执正常，停稳后三次查询 Iq 均为 0 A。记录在 build/logs/pulse-B6.txt 和 pulse-rest-B6.txt。实际相电流没有用外部仪器测量。

## 速度测试 A7

速度配置由 tools/build_g474.py 的 --speed 参数单独启用，不能执行电流脉冲。以本地定时器控制每段 2 秒，失能滑行后连续检测停稳，再静止 2 秒。未写入电流上限寄存器 0x7018，测试前后读到 20 A。每次使能前验证电机身份、静止状态、模式、供电与近期上位机通信。失去监控不会启动下一段。发生异常时请求停机，不自动重试。

2026-12-17 ID 5 正反转四轮实测，累计驱动 16,000 ms，共 7,904 组反馈。各段取 0.9 秒后的样本计算稳态均速。以下 Iq 是从电机读取的滤波电流，峰值可能低于真实瞬时峰值。

| 轮次 | 正向均速 rpm | 反向均速 rpm | 正向峰值电流绝对值 A | 反向峰值电流绝对值 A |
|---|---:|---:|---:|---:|
| 1 | 200.548 | −200.652 | 6.6296 | 6.3378 |
| 2 | 200.512 | −200.518 | 5.9211 | 5.9590 |
| 3 | 200.594 | −200.638 | 6.2734 | 6.6399 |
| 4 | 200.605 | −200.559 | 6.7634 | 6.4941 |

母线电压范围 23.112～23.396 V，最后已失能，Iq 为 0 A，CAN 错误计数为 0。由于按时间运行、失能后滑行，最后相对起点偏移约 +12.85°。日志位于 build/logs/speed-A7.txt。

## 2026-12-18 复测

- 位置配置 B8、GPIO 诊断 A9、两机枚举 B10 及双机位置控制 A11 均为独立的台架配置。A9 用 tools/pin_scan.py 扫描 42 个空网引脚，第二次返修后三轮无异常联动。
- 当前安装的是 A11。双机结果及参数恢复见 [双机实测记录](DUAL-TEST.md)。之前文中的固件槽号和版本是相应阶段的历史状态。请勿直接重放早期更新示例。
