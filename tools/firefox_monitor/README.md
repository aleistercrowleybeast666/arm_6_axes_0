# Firefox 独立无负载单电机试验工具

独立机械臂工具，不修改SilverStar。参考GSHC真实命令目录白名单、发送不等于确认/完成原则，不移植飞控指令。Firefox通过Python本机串口桥访问，无需WebSerial。

## 启动
双击start_monitor.bat（或python -B bridge.py），Firefox打开 http://127.0.0.1:8766/ 。只监听loopback，不自动开串口。刷新后选DAPLink自带无线串口对应COM，115200 8N1，显式确认连接。串口打开可能导致设备复位，DTR/RTS已请求低，真实硬件行为未验证。

## 观察与有限动作
选择真实电机ID/host/profile，点被动监听获取ARM1。禁能电机若不主动反馈就无曲线，不盲目Enable。运动候选使用mode2/7018电流限制，不用MIT假限流。

只接一个独立无负载电机，预备独立断电方式；不是整机软限位调试。输入用户确认的局部试验窗口（相对当前原始电机角，±175mrad以内）、100..500mA试验电流，点击准备。PREPARE会发STOP卸力并配置/读回参数；READY期间50ms STOP刷新禁能反馈，最多30s。务必先填写RUN速度、时间、位移，再确认当前物理净空参考并明确ARM，只有MCU报告HOLDING且ARM后参数复核成功才RUN。ARM通电最长3s，RUN最长2s、速度<=100mrad/s、位移<=100mrad；软件上限不是机械安全保证。每个动作使用MCU session/next_nonce，只发一次不自动重试。首次Enable瞬态仍须受控实机验证。

红色STOP发送零速度/禁能请求。只有新鲜VT1 stop_confirmed=1才是收到电机禁能且近零反馈，不把串口发送成功当停止。CAN断线时MCU无法保证远端停止；关页、断桥、拔串口不等于急停。必须可物理断电。

## 数据
ARM1为真实Type2被动反馈，t_ms是MCU接收tick，age_ms为发送时年龄，PC接收年龄叠加后500ms失效。位置为电机编码器非关节零位；profile0=手册表格±4π，1=同手册示例±12.5；资料自身冲突，不代表已确认新旧固件版本。state是Type2运行状态而非run_mode。VT1为试验状态，powered_ms是距enable经过时间，不是仍通电证明。图横轴为PC接收单调时间。无新反馈不补零，不连跨500ms缺口。最多保留2000样本/150行原文；断开清空，需先导出。打印/JSON仅当前有界窗口，不是全程日志归档。

## 防误调用与验证
loopback绑定、Host/Origin检查、随机token、严格动作白名单及本地新鲜MCU状态/nonce复核；不允许任意原始命令，不安装服务或改防火墙。无模拟数据混入。测试不打开真实串口。

执行python -B -m unittest -v test_bridge及node --check ui_syntax_check.js。真实Firefox渲染、DAPLink串口、MCU/电机运动尚未验证。未自动烧录或驱动。
