# 麟巧六轴蓝牙控制台 0.3.0

适用 Arm-R9F、SRA 1.4、模型 `4425ba64`，配套 ESP32-S3 无线服务 BLE v1 和 STM32G474 应用。工程台架版，不能作为量产软件或安全系统。见[项目交接](ARM_R9F_HANDOFF.md)和[有线首次安装](CONSUMER_G474_QUICKSTART.md)。

## 先体验，再联机

1. Windows x64 解压整个 `LinqiaoArmBLE-win-x64.zip`，打开目录中的 `LinqiaoArmBLE.exe`。Android 10 及以上安装 `LinqiaoArmBLE-android.apk`，需要较新的系统 WebView。工程 APK 使用本地开发签名，包名 `cn.linqiao.armble`。未生成 iOS 安装包。
2. **离线演示** 可直接查看六轴、TCP 和三种视角，试单步点动、回位和停止。角度为模拟值，演示不会访问蓝牙。连杆按正运动学绘制，TCP 是计算值，画面没有碰撞检测能力。
3. **实物首次验证** 先确认独立机械支撑、工作区隔离、实体急停和防坠措施。优先只读目标 `consumer_g474_no_j3`，它仍会发失能/查询帧，不能承重。检查引导程序和应用地址，再按[快速开始](CONSUMER_G474_QUICKSTART.md)处理固件。不要在悬空、带载、靠保持力矩支撑时升级或重启。
4. 打开系统蓝牙，点 **连接蓝牙**，选择与机身一致的 `LQ-...`。无需连接热点。Android 12+ 申请附近设备权限，Android 10/11 扫描需要位置权限并可能需要打开系统定位。应用无联网权限。参见 [Android 蓝牙权限](https://developer.android.com/develop/connectivity/bluetooth/bt-permissions) 和 [Electron 设备选择](https://www.electronjs.org/docs/latest/tutorial/devices)。
5. 首次连接仅查看。核对设备、机型、STM32 在线状态、六轴反馈和角度方向。上电第一次有效反馈会被赋为前趴参考 `[0,100.5,12,0,-22.5,0]°`。即使画面正确也可能真实摆错。用工装和独立测量验证，严禁用“回初始位”寻找机械零点。
6. **仅限已完成上述检查的受控运动台架**，运行版须确认整机独立保护链有效。连接后短按并松开 SW2，再点解锁，输入本机无线升级密码，确认实物条件。开发默认配置见[快速开始](CONSUMER_G474_QUICKSTART.md)。**长按 3 秒会清除路由器配置并恢复默认密码。** 短按授权窗口为 120 秒，期间再次短按不续期。重新连接需重新授权。
7. 单击只发一步，步长 0.5°、1° 或 2°。回位需再确认，六轴会同时运动。两者均走板内 `MOVE_JOINTS`，速度和加速度上限按配置的 10% 缩放，实际制动距离需实测。回位前检查工作区和完整路径。手机退后台或桌面页面隐藏时断开，关屏与断线不保证立即停住。
8. **软件停止** 只请求停止本次蓝牙动作，正常结果是 STM32 尝试受控保持。停止未确认、掉线、关节异常或姿态不符时，按现场独立保护流程处理，先排除风险，禁止反复发送指令。不能依靠无线按钮代替实体急停，也不能假设掉电后重力轴仍能保持。

## 常见现象

| 界面 | 处理 |
| --- | --- |
| 找不到设备 | 确认蓝牙、权限、机身编号，关闭另一个占用该 BLE 连接的客户端。若设备广播名相同，先核实是哪一台。 |
| 只显示旧版固件 | 旧 BLE 只能发现、读信息、配网。核对 ESP32 版本和 G474 模型，避免混用 `release/consumer` 历史包。 |
| 主控离线、只读、无角度 | 分别检查板内 UART、应用类型、各电机 ID、反馈与故障。角度无效时显示横杠，不补零。只读固件不会解锁运动。 |
| 模型不符或已占用 | 核对 `4425ba64`、旧动作、后台上传、示教和升级任务。关闭前一个控制端后重新查状态，不重发运动。 |
| 回位受限 | 直达路径触发 J2 与 J2+J3 的组合保护。SDK 的 `STOW_FOLDED` 就有这个问题。不要通过修改阈值强制执行。 |
| BLE 写成功但未运动 | GATT 写应答仅表示请求入队。看命令序号、主控状态及最终反馈，禁止把超时或“已接收”当作已完成。 |

## 实现边界

- Windows 使用 [Electron 主进程](../tools/arm_ble/desktop/main.js) 和 Web Bluetooth。Android 使用[本地 WebView 与原生 GATT](../tools/arm_ble/android/MainActivity.java)。共享[界面](../tools/arm_ble/web/app.js)与[协议模块](../tools/arm_ble/web/protocol.js)。客户端不保存明文口令，不支持 BLE 传动作文件、OTA 或远程联网。
- GATT 回调与 UART 控制任务分离。ESP32 同时只处理一个普通 BLE 命令，停止可覆盖排队的启动。BLE 授权占用控制权时，Wi-Fi 的普通写入、动作库和升级请求会被拒绝。保留状态查询及已鉴权的 HTTP 停止请求。结束授权最直接的方法是断开连接。
- 设备端工作线程通常每 120 ms 检查一次，客户端读取结束后约 160 ms 再读。普通请求队列等待超过 350 ms 时不启动运动，状态快照达 500 ms 后禁止当作新鲜反馈。前台读取中断达到 700 ms、授权过期或断开时，设备停止为该动作续租并尝试保持。若 ESP32 停止工作，G474 有约 1.2 s 的独立动作所有者超时。这些是软件阈值，不能相加当作实测停机时间或保证。
- 仅对手动命令做会话认证。仍存在共享开发密码、未加密的状态读取、旧式配网、明文 HTTP 和未签名镜像等风险。只应在隔离的测试环境使用。HMAC 无法保证遥测机密性，也不能证明电机已停止。

## BLE v1 接口

服务 `0000a600-6c71-4172-6d36-723966000001`。特征使用相同 UUID 前缀，仅最后一位不同。新特征均为 20 字节，适配 23 字节 ATT MTU。所有多字节数值小端序。具体实现见 [network.c](../Wireless/esp32s3/main/network.c)、[ble_service.c](../Wireless/esp32s3/main/ble_service.c)、[ble_remote.c](../Wireless/esp32s3/main/ble_remote.c)。

| 末位 | 方向 | 内容 |
| --- | --- | --- |
| 2 | 读 | 兼容 JSON，含 id、ssid、ap、ip、stm、ota，新服务另含 `ble:1`。 |
| 3 | 写 | 旧版 Wi-Fi 配置 JSON。新控制台不使用。 |
| 4 | 读 | 授权窗随机数 12 B、STM32 boot ID 4 B、模型 ID 4 B。短按成功后读取，重连不能复用。 |
| 5 | 写并等待响应 | 命令头 8 B 和认证标签 12 B。回复只确认收到写请求。 |
| 6 | 读 | 最新状态、命令确认、授权剩余时间、六轴反馈。 |

**命令头** 依次为版本 1、操作码、递增序号 u16（1 至 65535）、轴号 u8（J1 至 J6 对应 0 至 5）、保留字节 0、增量 i16（百分度）。操作码 1 申请控制、2 单步、3 回前趴位、4 停止。单步增量仅限 ±50、±100、±200，其他命令轴号和增量填零。认证标签取 `HMAC-SHA256(UTF8(设备无线升级密码), 特征4的20字节 || 命令头8字节)` 前 12 字节。每个授权窗更换随机数，不重试运动。

**状态** 字节 0 为版本，1 为标志，2 为运动状态，3 为运动结果，4–5 为应答序号，6 为 BLE 操作结果，7 为剩余秒数，8–19 为六个有符号 i16 角度（百分度）。标志位 0 到 6 依次表示主控在线、允许执行、反馈有效、窗口开放、已获控制权、正在管理本次动作、模型一致。仅在在线、反馈有效且模型一致时解析角度。运动状态和异常枚举见 [motion_program.h](../Consumer/motion_program.h)，BLE 结果枚举见 [ble_remote.h](../Wireless/esp32s3/main/ble_remote.h)。

## 从源码构建

从仓库根目录执行。Windows 需要 Electron 45.4.1 x64 的已解压运行时，脚本只复用运行时和许可证，使用本仓库的 `resources/app`。Android 构建使用 JDK 21、Android Platform 35、Build Tools 35.0.0，不要求 Gradle。示例中的运行时和 SDK 目录换成本机路径。

```powershell
./tools/arm_ble/build-windows.ps1 -Runtime D:/tools/electron-45.4.1-win32-x64
./tools/arm_ble/build-android.ps1 -SdkRoot D:/tools/Android/Sdk
node --test tools/arm_ble/tests/protocol.test.js
npm install --prefix build/arm-ble/qa --ignore-scripts --no-audit --no-fund playwright-core@1.58.2
node --test tools/arm_ble/tests/ui.test.js
```

Windows 脚本构建时会启动隐藏的离线自检。Android 默认生成本机开发用密钥，位于 `%LOCALAPPDATA%/LinqiaoArmBLE/dev`，不随包分发。正式发布需要另行签名和更新策略。测试使用本机 Edge，也可设置 `ARM_BLE_BROWSER` 指向其他 Chromium 可执行文件。界面测试读取两个包内的实际资源并模拟 GATT，未运行 Android 系统或操作硬件。ESP32 和 G474 构建见[快速开始](CONSUMER_G474_QUICKSTART.md)。

完成两端客户端、STM32 两个应用和引导程序、ESP32 固件构建后，运行 `python tools/arm_ble/package.py`。脚本检查客户端资源、镜像入口和分区，写入 `deliverables/arm-r9f-ble-YYYYMMDD/`。如已跑完界面测试和[模型复算](ARM_R9F_HANDOFF.md)，可把复算的 `--output` 指向 `build/arm-ble/qa/model-check.json`，再给打包脚本加 `--with-qa` 一并收录离线预览和复算记录。
