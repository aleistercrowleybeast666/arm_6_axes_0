# 六轴路径执行（离线验证版）

本轮未烧录、未连接串口、未驱动电机。已有 A6TR 路径格式与上传流程不变。
**当前只确认过末端电机 ID 6；六轴 ID/方向/零点、装配软限位与自碰撞仍须实测。**
甲方未来减速器的碰撞锁止不视为现有硬件保护。理论模型 hash 不是机械验证证书。

## 使用边界

- 不在上电时自动使能、归零或去 STOW。必须显式配置六轴再执行。
- 新执行服务使用 CyberGear 模式 1（电机内部位置环），不是单轴调试的主控双环 PID；单轴 PID 功能未改。
- 200 Hz 插补/位置下发。A6TR 样本支持 10/20/40 ms，最多 4096 帧，模型 ID 由 `path model` 提供。
- 全段限位、速度、加速度、CRC 在动作前验证；首点须接近实际姿态，不自动移动到首点。
- 六轴模式、限速、限流、初始位置有写入和读回，使能后再次核验。
- 任一轴反馈超时/温度/故障/越限/跟随偏差/总线错误触发全六轴禁能。停止有新反馈确认和超时结果。
- **禁能会释放力矩，不是制动或重力保持。需外部支撑机械臂、可用的物理断电/急停；CAN 故障下无法保证禁能到达。**
- 禁止自行放宽限流用于负载保持；当前保守调试上限每轴 0.5 A、0.5 rad/s。低限流可能不足以支撑装配负载。
- 独占 CAN 输出：与扫描、改 ID、单轴 PID、旧动作执行互斥。执行中的路径缓冲不可覆盖。
- 执行可从 PC/串口与屏幕导入/自定义路径启动入口触发，使用同一服务与真实状态；屏幕六轴配置先由 PC 完成。原工厂配方附带 force/home 步骤，本轮不伪称已实现整套配方；屏幕保留旧配方就绪条件，不转为直接文件执行。

## 命令合同

参数都是十进制整数，行以换行结尾。J 为 1..6，是逻辑基座到末端顺序，不自动代表电机 ID。

```
path axis J ID PROFILE SIGN ZERO_MDEG
path limits J LOW_MDEG HIGH_MDEG SPEED_MDEG_S ACC_MDEG_S2 CURRENT_MA
path commit HOST
path execute NAME.bin
path execute builtin N
path runstatus
path feedback J
path stop
```

- 每轴分别设置 axis/limits 后再 commit；只在 RAM 保存，复位后需重新配置。
- PROFILE 0=手册 ±4π 反馈，1=历史 ±12.5rad 反馈。SIGN 为 ±1。
- 原始电机角 `motor = ZERO + SIGN * logical_joint`，ZERO 是对应逻辑机械零点的**实测电机角**，不写入电机零位。
- 角度单位毫度（1000=1°），速度毫度/秒，加速度毫度/秒²，电流毫安。
- CLI 速度 1..28000 毫度/秒，加速度 1..60000 毫度/秒²，电流 1..500mA；此处不提供默认实机映射。
- builtin N=1..3 对应 small/medium/large 文件；原 home 没有文件，不提供假定原点自动动作。
- runstatus 的 result 是 ArmResult，load_result 是 TrackResult，不能混读。收到加载接受并不代表已运行/已完成。
- state: 0 idle,1 preparing,2 enabling,3 verifying,4 running,5 settling,6 stopping,7 done,8 fault。
- 完成要求 state=7 且 stop_confirmed=1；fault 或 stop_confirmed=0 必须检查实际电机状态。
- feedback 仅报告本次执行采集的反馈及 age_ms，valid=1 不代表数据仍新鲜；不自动刷新已结束会话。
- STOP 在文件加载期间也有效；会等待存储任务返回并释放缓冲，不会随后启动。

## 产品线扩展

桌面/网页模型可扩展，但固件 A6TR 的当前 model_id 来自编译时几何规范；换型号必须同步固件几何/映射、重新验证后导出匹配轨迹，不能只把文件 hash 改成当前值。模型换用碰撞保护电机时需新增驱动/能力与保护验证，不能沿用 CyberGear 模式1假设。

## 离线证据

新增 six_axis_path / path_execution_cli 主机测试及 transport 两种输出门测试。覆盖六轴成功执行、完整轨迹/CRC/模型/配置拒绝、初始偏差、参数读回不符、丢反馈/故障全停、陈旧停止应答、真实末点发送、加载取消与缓冲所有权。硬件结论须用户上机获得。
