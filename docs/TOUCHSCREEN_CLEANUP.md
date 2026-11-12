# 2026-10-22 触屏版清理

依据用户确认的新原理图和 `firmware-pin-correspondence-20261022.csv`，当前触屏分支移除：
OLED PB10/PB11、编码器 PA6/PA7、编码器按键 PC4、前进/返回/实体软件停止 PE9/PE10/PE11。
不为匹配旧固件把已删硬件加回去。

已清理旧 I2C2/TIM3 包装、GPIO 标签/初始化/EXTI11、UI 与控制任务轮询、物理停止 ISR 入口、OLED 重试/显示、旧位图字体与相关生成器。
HMI 输入只由经过帧/令牌/释放校验的串口事件产生。`LocalUi` 是可移植菜单模型，名称中的 Local 不表示仍使用实体面板；历史事件枚举名 ENCODER_PRESS/NEXT/PREV 继续作为 HMI 确认/导航的内部名称，既有协议不改号。

保留：StartupManager、OperationManager、RobotControl、轨迹/录制/TF、压力采样、软件停止锁存与清队列、停止后不自动续播、限位与全部电机输出校验。
实体 PE11 已删除，但屏幕 key 5 → App_RequestSoftStop → OperationManager_SoftStop 保留；HX711 PD8 的 EXTI9_5 不受影响。
软件停止不等于硬件急停，不能宣称新板仍有已拆除的独立实体软件停止键。

`firmware` CMake preset 和 EIDE Debug 显式选择 HMI=1；裸 CMake 选项及头文件默认仍为 OFF，可用于禁用串口的离线构建。
不启用电机输出；`ARM_ENABLE_MOTOR_OUTPUT=0`、未配置 ID 和真实手拖后端限制均保持。
USART1 PA9/PA10 仍由 BSP/hmi_uart.c 唯一拥有，不额外让 CubeMX 生成第二个 USART1 句柄/IRQ。

旧版源码与原构建固定在 `pre-hmi-baseline-2026-10-21`、main 的 b8e050b；清理仅发生在 feature/dwin-dgusii-hmi。
不通过重置、清理用户文件或移动标签回滚。旧 GUI v1 与备份目录保留，新增简化 GUI 位于 hmi/gui_v2。

注意：本轮没有改变 StartupManager 的 STOW→HOME 启动政策。未来若要求完成实机配置后仍必须先由屏幕授权才能展开，需要单独评审启动授权门；不能把移除旧输入误认为完成这项改造。
屏端原生工程及 token/key/真实释放桥接仍需 DGUS 编辑器落实，预览不是可烧录 DWIN_SET。

验证结果（2026-10-22）：

- CMake host CTest **9/9 通过**（基础、业务、DGUS、串口开关、轨迹工具、旧输入清理和 CAN 输出门）。
- CMake firmware（HMI=ON）、独立 firmware-no-hmi（OFF）及 EIDE Debug 构建全部通过；输出门仍为0。
- 三个 ELF 都不存在旧面板、I2C2/TIM3 和 OLED 的可执行符号；仍保留 StartupManager、OperationManager、TrackPlayer/Recorder、StorageService 与软件停止入口，无堆分配符号。
- CubeMX 集成脚本在隔离副本上连续运行保持幂等；带旧 PA6 编码器配置的 IOC 被写入前拒绝。
- 52 个运动、限制和核心业务实现文件 SHA256 与清理前一致；main 和 annotated baseline tag 对象未变化。
- GUI v2：两个主页面、四个状态模板，PNG 检查和离线交互检查通过；不是可直接烧录的 DGUS 工程。

证据见 hmi/gui_v2/qa/firmware.json、integrator.json、report.json、interaction.json 及 VERIFICATION.md。
未连接设备、运行电机、烧录、操作 EDA、提交或推送。当前修改留在 feature/dwin-dgusii-hmi 工作区。
