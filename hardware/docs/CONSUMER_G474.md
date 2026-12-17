# 手机直连版控制板接口

主控选用 STM32G474RET6，LQFP64，512 KiB Flash、128 KiB SRAM，带三个 FDCAN 控制器。本固件使用 FDCAN1。手机连接由 ESP32-S3 承担，设备动作库存于 ESP，G4 从 RAM 独立输出轨迹。新版目标已去掉外部 HX711、TF 卡和工控屏的构建依赖。原 RevA 文件对应 F407 旧板。[ST 主控资料](https://www.st.com/en/microcontrollers-microprocessors/stm32g474re.html)

## 无 J3 纯无线核心板

此版本省去运动许可和示教支撑触点。下文 PB0、PB1 接线及实机回放、示教和保持功能仅适用于带 J3 的原板。无 J3 板使用独立目标，默认构建仍生成原版。

```powershell
cmake --preset consumer-g474
cmake --build --preset consumer-g474 --target consumer_g474_no_j3
```

新板产物为 `build/consumer-g474/consumer_g474_no_j3.{bin,hex,elf}`。G474 保留 8 MHz HSE、SWD、板内 USART2 和 CAN FD。上电后会主动轮询 moteus ID 1 至 6，只发送读寄存器查询并解析回包。PB0、PB1 不作输入，执行和示教能力位恒为 0，未注册运动回调。即使收到全部反馈也不会发出位置、示教或保持指令。该固件不能制动或支撑机械臂。

ESP32-S3 沿用原固件和配对键，仍需有效的设备身份配置。手机可配对、查询设备状态及管理 ESP 动作库。`ready`、`capabilities.execute` 和 `capabilities.teach` 为假时，启动和示教不可用。ESP 在启动动作前检查许可，因此上传至动作库不会自动将文件送到 G474。板内协议仍支持单独测试 A6TR 的接收和校验。原手机接口不显示各轴实时诊断数据。

主机测试 `consumer_moteus_no_j3` 覆盖无反馈、六轴回复、丢包及输入意外为高时的只读查询。`consumer_link_no_j3` 覆盖动作服务拒绝启动、板内发现、分块上传和直接下发启动或示教命令时的拒绝响应。无线射频、实际 CAN 帧和硬件运行仍须实测。

## 接线

| STM32 引脚 | 连接和用途 |
| --- | --- |
| PA12 / PA11 | FDCAN1_TX / RX，AF9，分别接收发器 TXD / RXD。候选 TCAN3413DR 的 VCC、VIO 接 3.3 V，STB 拉低进入正常模式，差分干线两端各 120 Ω。 |
| PA2 / PA3 | USART2_TX / RX，AF7，分别交叉接 ESP32-S3 的板内 RX / TX，共地，3.3 V，115200 8N1。 |
| PB0 | 运动许可，高有效，默认下拉；接本地物理安全链的辅助反馈触点。急停、断电防坠应由独立硬件实现。 |
| PB1 | 示教支撑许可，高有效，默认下拉；输入表示机械配重、外部支撑或经验证的负载支撑已经就绪。 |
| PF0 / PF1 | 8 MHz 外部晶体；PLL 输出 120 MHz，APB1 和 FDCAN 核时钟为 60 MHz。NUCLEO 等使用其他晶振的板卡要匹配时钟方案。 |
| PA13 / PA14、NRST | SWDIO / SWCLK、复位，供首次烧录和调试。 |

收发器必须满足 5 Mbit/s 数据相位及时延预算；线束拓扑和终端位置按最终整机验证。未来总线 ADC 使用独立设备标识和数据帧，避开下面的电机与主机地址。[TI 收发器资料](https://www.ti.com/product/TCAN3413)

## 已实现的驱动器配置

本版提供 mjbots moteus 参考适配。CAN FD 带 BRS，仲裁 1 Mbit/s、数据 5 Mbit/s，两个采样点均为 66.7%。J1 至 J6 按序使用设备 ID 1 至 6。主控使用 32 至 95 作为回复地址，轮换地址以丢弃过期回复。驱动器的输出圈数、零位和正方向必须对应动作文件中的关节坐标，要求六轴 home state 均为 2。甲方其他驱动器需按厂家帧表替换此适配。[CAN 协议](https://mjbots.github.io/moteus/protocol/can/) [寄存器表](https://mjbots.github.io/moteus/protocol/registers/)

上电仅轮询反馈。每毫秒访问一轴，六轴反馈有效期 24 ms。每次回包都核验型号寄存器 `0x100 == 0`、非零固件版本、寄存器表 `0x102 == 5`，以及输出轴已参考和故障码为零。主控轮换回复地址以排除上一次命令的晚到回包。新模式的首次确认要求六轴实际模式和转矩、比例、速度、积分限幅寄存器回读与指令一致。任何一轴丢失或回复不匹配都会阻止整组继续运行。[厂商型号常量](https://github.com/mjbots/moteus/blob/48464bf15800662b67f220026095ad351dec85e0/fw/moteus_hw.h) [寄存器实现](https://github.com/mjbots/moteus/blob/48464bf15800662b67f220026095ad351dec85e0/fw/moteus_controller.cc)

回放和停稳保持采用 1 N·m 参考转矩上限。拖动示教将位置增益、速度增益、积分限幅及输出转矩上限同时置零，以输出轴编码器记录手动动作。示教需要 PB0 和 PB1 同时有效，重力轴需要独立支撑。参考转矩值及轨迹误差阈值需依据甲方关节、减速比和实际负载复核。

正常停止后按当前实测关节角保持，确认六轴回包、误差 ≤1° 且速度绝对值 ≤1.8°/s 后返回成功。每个位置指令附带 50 ms 驱动器看门狗时间，过期后实际行为由每轴 `servo.timeout_mode` 决定，可以是停机、位置控制、零速阻尼或制动。重力轴的机械支撑要覆盖各驱动器丢包、复位或掉电的场景。丢许可、反馈过期或 CAN 故障后，主控取消待发位置帧并锁存故障。恢复前需确认各轴已受支撑、驱动器已停止，再复位控制板。手机软件停止的实际制动时间需上台架测量。[驱动器超时处理](https://github.com/mjbots/moteus/blob/48464bf15800662b67f220026095ad351dec85e0/fw/bldc_servo_control.h)

## 构建

在仓库根目录用 Arm GNU Toolchain、CMake 和 Ninja 构建。首次配置会获取固定 SHA256 的 ST CMSIS Device G4 v1.2.5 与 STM32G4 HAL v1.2.6。离线构建可将 `FETCHCONTENT_SOURCE_DIR_G4_DEVICE` 和 `FETCHCONTENT_SOURCE_DIR_G4_HAL` 指向对应解包目录。

```powershell
cmake --preset consumer-g474
cmake --build --preset consumer-g474
```

产物位于 `build/consumer-g474/consumer_g474.{bin,hex,elf}`，BIN 的起始地址为 `0x08000000`。链接使用连续 96 KiB 系统 SRAM，另 32 KiB CCM 保留。主机用例 `consumer_moteus_*` 覆盖字节向量、输出轴单位、六节点仿真中的示教→保持→回放、型号不符、部分使能、丢许可、过期回包和驱动重启。
