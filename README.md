> **当前样机 Arm-R9F · SRA 1.4** 使用 STM32G474RET6 + ESP32-S3、四轴 CyberGear 经典 CAN 和两轴宇树 GO-M8010-6 RS-485。样机无抱闸，前趴定位启动。先看[开发交接](docs/ARM_R9F_HANDOFF.md)、[蓝牙动作链与三维预演](docs/ARM_R9F_BLE.md)、[跟踪精度与固件闭环仿真](docs/ARM_R9F_TRACKING.md)、[首次安装](docs/CONSUMER_G474_QUICKSTART.md)、[板级接线](hardware/docs/CONSUMER_G474.md)和[无线方案](docs/ARM_R9F_WIRELESS_DESIGN.md)。当前仍在台架联调阶段，未完成整机验收。

> `release/consumer/` 是 12 月 3 日的历史包（模型 `6683cdeb`）。请勿与本工作树的模型 `4425ba64`、固件和动作混用。以下 F407、触屏及单轴说明归档保留。

> **消费版 / App / Python 与开发者仿真：** [首版产品规划](docs/CONSUMER_V1_PLAN.md) · [开发者模式、仿真与 ROS 2 决策](docs/DEVELOPER_SIM_AND_ROS2.md)。原始产品规划与开发者资料。

> F407 开发入口为仓库根目录 `arm-development.code-workspace`。单电机/VOFA/共享触屏 PID 见 [旧版开发说明](docs/CURRENT_DEVELOPMENT.md)。

# arm_0 Prototype 0 六轴机械臂控制固件

`arm_6_axes_0`，版本 **0.0.2**。STM32F407VET6 / CAN1 / 6× CyberGear / STM32 HAL / 全静态 FreeRTOS；包含独立 FK、Jacobian、数值 IK、关节限位及同步五次关节轨迹。

**默认不会运动**：六轴ID未分配、增益/限幅未 commissioning，`ARM_ENABLE_MOTOR_OUTPUT=0`。完成实物配置后启动策略为：人工摆到冻结 STOW → 捕获本次 runtime offset → 自动固定 STOW→HOME → 主菜单。无 Homing、无设备机械置零。

当前触屏板已按 2026-10-22 引脚审核移除旧 OLED、编码器和物理按键。
详见 [触屏清理说明](docs/TOUCHSCREEN_CLEANUP.md)。原面板版本保存在 pre-hmi-baseline-2026-10-21 与 main。

## 当前范围

- 保留原 HAL/CAN/FK/Jacobian/IK/限位/同步关节轨迹；新增 Startup/Command/Operation、静态 MotorBackend。
- SDIO4bit + FatFs 单任务所有者；BIN v1；48 KiB CCM、4096点、50Hz实际反馈录制，200Hz连续速度播放。先整条加载RAM再执行，录制结束才写TF。
- Factory三类独立Recipe、Force Hook（当前NONE，工艺TBD）；Custom播放结束保持、不自动HOME、不调用Factory Hook。
- ForceSensor N抽象 + HX711、校准持久化；DGUSII 串口屏菜单模型、令牌/释放校验、软件停止、只读 UART 调试与空闲校准。未接电机或压力模块也可浏览菜单、TF状态和轨迹文件；执行/录制仍检查原安全条件。
- 七个静态应用任务；全部静态内存；真实CyberGear手拖尚未调试，明确返回NOT_CONFIGURED。

未提供真实生产轨迹、蛋糕尺寸、压力阈值或安全增益。USB、Pi GUI、J7、挤奶油、Homing、动力学补偿和生产级力闭环不在本轮实现范围。

## 构建

依赖放在本机 PATH：Arm GNU Toolchain（已测试 14.3.Rel1）、CMake ≥3.20、Ninja、Python 3。Host 测试另需本机 GCC 或兼容编译器。HAL/CMSIS/FreeRTOS/FatFs 必要源码随仓库提交，新 clone 不需要下载子模块或机械仓库。

```powershell
cmake --preset firmware
cmake --build --preset firmware
cmake --preset host
cmake --build --preset host
ctest --preset host --verbose
python tools/kinematics_reference.py
python tools/check_invariants.py
```

产物：`build/firmware/arm_6_axes_0.elf`、`.bin`、`.hex`、`.map`。版本头在构建时生成，记录 HEAD（未提交修改加 `-dirty`）及机械 SHA。

EIDE：打开 `arm_6_axes_0.code-workspace`，选择 Debug / GCC，设置本机 Arm GCC 和 OpenOCD 路径。Build、Clean、Rebuild 由 EIDE 提供；产物在 `build/eide/Debug`。可通过 `python tools/build_eide.py` 检查已安装 EIDE 的真实构建后端（该附加脚本需要 PyYAML）；无需此脚本也能在 EIDE 构建。

## 硬件假设

HSE **8 MHz** → SYSCLK **168 MHz**，APB1 42 MHz、APB2 84 MHz。**HSE 频率依赖实际开发板**；若板上不是 8 MHz，先修改 `.ioc`、重新生成并核算 CAN timing。不得把 HSI 当作最终 CAN 时钟方案。

CAN1：PB8 RX / PB9 TX，AF9，1 Mbps。PA2/PA3 为 USART2 115200 UART；PA11/PA12 仍预留USB。引脚以用户提供的 `六轴机械臂.epro2` 为基准，见 [HARDWARE_PINOUT](docs/HARDWARE_PINOUT.md)。必须使用外部 CAN 收发器。

## 机械基线与已知限制

机械 SHA：`1b1cc4982e09ccf0d09f9921e68e24940a76d877`，尺寸链 **180/320/290/60/86/90 mm**。CAKE_APPROACH 的 TCP 为 **[500, 0, 210] mm**。

所有关节 hard limit 都是 `CAD_PROVISIONAL_LIMIT`，没有完成实物验证。软限默认向内收 2°，仅为可配置开发值。STOW 的 J3=-150° 位于 CAD 下限，只有 StartupManager 的固定、单调 STOW→HOME 使用 hard→soft 逃逸；普通运动和回放仍拒绝 STOW。不能用裁剪姿态来掩盖该差异。

CyberGear 手册 ±4π 与部分开源实现 ±12.5 的差异见协议文档；必须按电机固件实测后选择 profile。关节限位不能替代自碰撞/环境碰撞检查，数值 IK 收敛也不代表路径安全。

## 文档

串口屏第一阶段位于独立 `feature/dwin-dgusii-hmi` 分支，基线标签为
`pre-hmi-baseline-2026-10-21`（`b8e050bcc8370b706c4f6ccbc4ae8f9c073de41a`）。
已加入 DGUSII 协议、界面事件/变量接口及可关闭的 USART1 软件适配，默认关闭；
屏幕接口待确认，尚未生成可下载的 DGUS 页面工程、未刷写或运行硬件。
菜单假设、VP 表、离线测试和回滚方式见 [DWIN_HMI](docs/DWIN_HMI.md)。

- [整机架构与RTOS](docs/SYSTEM_ARCHITECTURE.md)、[普通用户流程](docs/USER_WORKFLOW.md)
- [轨迹格式与PC工具](docs/TRACK_FORMAT.md)、[TF所有权与保存](docs/STORAGE.md)
- [压力与校准](docs/FORCE_SENSOR.md)、[本地菜单](docs/UI_LOCAL.md)、[电机替换接口](docs/MOTOR_BACKEND.md)
- [测试验收](docs/TEST_REPORT.md)、[首次调试](docs/BRINGUP.md)、[安全边界](docs/SAFETY.md)
- [引脚/IRQ](docs/HARDWARE_PINOUT.md)、[生成维护/CubeMX提示](docs/ARCHITECTURE.md)、[后续工作](docs/NEXT_STEPS.md)
- [机械基线](docs/MECHANICAL_BASELINE.md)、[FK](docs/KINEMATICS.md)、[IK](docs/IK.md)、[CyberGear](docs/CYBERGEAR_PROTOCOL.md)

本轮软件结果见测试报告；**NOT TESTED ON HARDWARE**。Host和cross build不能替代实际电机、TF、DWIN 屏、HX711 或急停验收。
