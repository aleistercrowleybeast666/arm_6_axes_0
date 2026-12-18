# CyberGear 单电机离线模型

这是用两台 CyberGear 空载数据共同拟合的单台输出轴位置模式模型。Simulink 版本所有块都在同一层，默认从静止走到 π rad。计算步长 1 ms，仿真时长 0.4 s。无需电机、板卡、网络、串口、CAN、Python 或仿真硬件支持包。运行和改参数不会下发指令。

## 在 Simulink 使用

把 MATLAB 当前目录切到 [simulink](simulink)。直接打开 [CyberGearOffline.mdl](simulink/CyberGearOffline.mdl)，运行后双击 Position_rad 和 Speed_rad_s 两个 Scope。也可以在该目录输入下面一行，让 Simulink 用自身的建模接口从头生成 CyberGearGeneric.slx，随即仿真并画图。两种方式互相独立。

```matlab
[model, out] = make_cybergear
```

[make_cybergear.m](simulink/make_cybergear.m) 适用于带 Simulink 的 MATLAB R2019a 或更新环境，使用 readmatrix。运行前请保留同目录的 [reference.csv](simulink/reference.csv)。脚本不会覆盖已有的 SLX。生成一次以后，直接打开 SLX 调参即可。cg_state 的两列为输出轴角度和转速。脚本只对出厂示例做 401 个采样点的数值对照。MDL 与 M 文件由同一个信号图生成。已在 Python 逐步复核 Fcn 方程与状态更新。本机没有 MATLAB，尚未在 Simulink 中实际加载、编译或运行。

| 可调 Constant | 默认值 | 含义 |
|---|---:|---|
| Target_rad | pi | 绝对目标位置，rad。负值反转。也可以接自己的离散角度信号 |
| Position_Kp | 47 | 位置环比例增益。实测范围 30～53 |
| Speed_Kp | 1.15 | 速度环比例增益。实测 1.00 与 1.15 |
| Limit_rad_s | 30 | 位置模式速度上限，rad/s。实测 12 与 30 |

速度环 Ki 固定为 0.002。模型使用等效积分、制动、速度饱和和滞后参数，它们由数据辨识得出，不能直接写入电机寄存器。初始角度可通过 Memory_q 的初值设置，单位 rad。用其他输入替换 Target_rad 时保留 1 ms 离散步长。

## 误差与适用范围

数据来自麟巧 R8 B12 和两台空载电机，供电约 23 V。每组只保存第一轮去程与回程各 120 点，两个方向分别从实测起点计算。目标帧发送前开始计时。每轴先读位置与速度，再读滤波 Iq 和电压。时间戳取读完速度的时刻，分辨率 0.1 ms，采样间隔约 3 ms。各寄存器非同时采样。回程目标按去程静止角重建，有约 0.01° 量化及失能后的轻微漂移。原始波形仅覆盖前约 0.36 s，末端持续稳定另由 STM32 统计。

- 第 1～5 组共 2,400 点拟合，包含两个方向、两台电机、速度上限 12 和 30 rad/s。
- 第 6 组保留 480 点，位置 Kp 47 从未参与拟合。全部从静止开始，仿真期间不用实测位置修正轨迹。验证是同两台样机、相同台架、新增益下的插值验证。不能推断其他负载、型号或整臂上的误差。

| 第 6 组 | 角度 RMSE | 最大绝对角度误差 | 速度 RMSE |
|---|---:|---:|---:|
| ID 1 | 1.305° | 2.871° | 0.671 rad/s |
| ID 5 | 0.768° | 1.609° | 0.555 rad/s |
| 合并 | 1.071° | 2.871° | 0.616 rad/s |

![通用模型的实测对照](validation.png)

适合预演空载 180° 阶跃、比较时间尺度与控制流程。对小角度、连续轨迹、反向间隙、不同电压、失能滑行、过载、重力、弹性、带臂振动和热保护尚未验证。空载模型不能用于确定碰撞余量、负载下的稳定裕度或电流保护值。没有实现运控模式的 Kd、前馈扭矩或电机内部固件。

## 方程和可追溯数据

位置误差经比例和速度饱和得到速度参考，速度误差经分段增益、泄漏积分和防积分饱和得到等效加速度需求。再经过幅值限制、一阶滞后及转速上限衰减，按恒加速度推进输出轴角度和速度。模型包含角度、速度、积分和滞后四个状态。ID 1 和 ID 5 的单独拟合只作诊断，两个 Simulink 入口均使用 parameters.json 中的 generic 参数。

另有 Python 中的简化机械方程，使用输出轴速度 ω 和经滤波的反馈 Iq。通用估计为 dω/dt ≈ 261.06 Iq − 4.25 ω − 5.22 tanh(ω/0.6)。由约 15 ms 滑动窗口的速度增量拟合，保留组速度增量 RMSE 约 0.81 rad/s。仅辨识到电流到加速度的比值和等效损耗。单独的转动惯量和力矩常数尚不可辨识，有载计算须标定输出轴每安培 Iq 对应的有效扭矩。该方程与位置模式等效模型分开使用，避免重复计算动力学。

- [bench.csv](bench.csv) 收录六组台架波形，[trials.json](trials.json) 记录每组峰值与停稳数据，[validation.csv](validation.csv) 对齐实测与通用模型预测。
- [cybergear.py](cybergear.py) 使用 Python 标准库即可离线仿真。在本目录导入 Drive 和 parameters，创建 drive = Drive(parameters()['position'])，每 1 ms 调用一次 drive.step(goal_rad)。
- 重算需要 Python 3.10+、NumPy、SciPy，导出图片另需 Matplotlib。依次运行 python identify.py、python validate.py --export、python simulink_export.py。仅重放模型时不需要重新拟合。已用 Python 3.13、NumPy 2.5.5、SciPy 1.18.1、Matplotlib 3.11.2 验证。
- [台架调参记录](../TUNING.md) 描述实机试验。[CyberGear 说明书](https://wiki.aifitlab.com/xiaomi-cybergear-docs/xiaomi-cybergear-micro-motor-user-manual) 列出了控制模式和寄存器。[MathWorks 模型格式](https://www.mathworks.com/help/simulink/ug/save-models.html) 和 [Fcn 表达式](https://www.mathworks.com/help/simulink/slref/fcn.html) 可供核对。
