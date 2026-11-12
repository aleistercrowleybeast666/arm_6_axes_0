# 当前主工作区

后续只在本仓库修改源码，通过 Git 分支/提交保存版本，不再复制多个完整候选工程。

- VS Code：根目录 `arm-development.code-workspace`。
- 源码：`App` / `BSP` / `Debug` / `Motor` / `UI` 等原有目录。
- 屏源与唯一正式屏包：`hmi/gui_v5`，以其 README 的官方编译验证状态为准。
- 构建：`cmake --preset host`、`cmake --build --preset host`、`ctest --preset host`；电机固件使用 `motor-crc0` 或 `motor-crc1`。
- VS Code 的 Build CRC0/CRC1 只构建。FLASH CRC0/CRC1 和明确标注 flash+debug 的 F5 配置才写硬件，不会打开工作区自动烧录。CRC应匹配真实屏设置。
- 当前正式固件输出：`build/motor-crc0`、`build/motor-crc1`，导出可位于忽略的 `release/current`。旧离线候选只是迁移来源，不是后续开发入口。

## 功能与边界

保留单ID识别/确认后修改、VOFA FireWater、模式2限时速度试验、模式3主控完整双PID、屏/串口共享单一控制服务、FAT32/exFAT 64GB卡相关软件支持。没有真实卡/电机/屏验证就不宣称硬件已经可用。

当前屏试验为四阶段：准备 → 确认净空 → 使能 → 运行。先以 `motor pid config ID HOST PROFILE mA LOW HIGH isolated` 保存实际单电机配置。新命令只改RAM，不发送CAN。完整说明见 `commissioning/README_触屏与串口共享PID.md` 和 `commissioning/PID_完整命令与VOFA.md`。

默认上电不使能，不自动调PID。模式3电流仅是主控命令限幅，非独立硬件限流保证。未知ID/协议档/参考不作猜测，准备会卸力，需隔离支撑且可独立断电。正常离页请求停止，成功确认后可重新准备；故障或停止确认超时仍锁止。

## 保留的辅助资料

- `docs/commissioning/geometry`：历史几何候选与离散点检查。不是已校准关节范围，不自动写入固件；原STEP输入保留在独立3D模型目录。
- `tools/firefox_monitor`：可选模式2浏览器监视工具，兼容 ARM1/VT1，**不支持当前模式3双PID CP1/PCF控制**。主PID使用VOFA或匹配屏。串口不能被两工具同时占用。
- 集成来源与验证摘要：`docs/verification/main_integration.json`。

## Git

`integration/single-pid-gui-20261112` 的第一提交 `5a74d1c` 原样保存集成前已有源码修改/删除，后续提交才是本次候选集成。只在本地提交，未推送远端。不要把 build、缓存、旧候选包或临时完整工程加入Git。
