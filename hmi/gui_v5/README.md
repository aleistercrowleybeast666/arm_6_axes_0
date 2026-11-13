# 麟巧触屏 GUI v5

这里是主工作区内唯一当前屏幕工程。固件源码位于仓库根目录，屏幕源与固件一并由 Git 管理。

## 使用位置
- `dist/DWIN_SET/`：官方编译的上屏资源，复制整个 DWIN_SET 文件夹到屏幕 TF 卡根目录。
- `dist/GUI_overlay_v5.zip`：同一份资源的压缩包，便于转交；不重复入 Git。
- `native-v5/DWprj.hmi`：官方 DGUS 可编辑工程。
- `design-v5/generate_v5.py`：页面视觉和触区单一源；48页深浅色/中英文。
- `design-v5/CURRENT_PID_GUI_CONTRACT.json`：配套固件的按键/VP/文本行协议。

## 必须配套固件
新屏单轴操作使用主控模式3电流 PID 服务，必须与本仓当前已集成的 single-pid-gui 固件配套。不能混用旧 gui-loops、single-pid 或旧 v4 屏资源：相同按钮码的语义已变化。

主菜单是动作库、调试、设置；开发者首页只保留单轴调试。串口先完成当前单台电机的纯内存配置，屏上依次准备、确认净空、使能、运行。PID六参数编辑后必须明确应用。屏幕不能抢占串口试验控制权。

这是单台隔离支撑台架调试，不是已完成六轴整机标定。准备可能卸力，首次使能瞬态和 CAN 断线停机尚未实机验证，必须准备独立断电。切页/断链会请求停止，但软件请求不等于物理急停。

## 上屏
使用此前确认的16GB屏幕卡，FAT32，4096字节分配单元。先备份卡中需要保留的内容；本工程不会格式化卡。屏幕断电后插卡，上电等待下载完成，再断电拔卡后重启。不要带电插拔升级卡。
包不主动改变屏幕串口CRC配置；MCU烧录版本仍需与实际屏配置匹配。升级屏幕不等于已经烧录主控。

## 修改和再生
运行 `Regenerate-Source.ps1` 只生成图片和可编辑原生工程，不烧录、不改电机。运行前应在官方编辑器保存并关闭这份工程，避免图片锁定；脚本不会杀进程或丢弃未保存更改。
官方 DGUS 的 Generate 和 ICL 工具生成二进制后，再运行原生验证器；不得将只有预览图的目录称为可上屏包。

Git 跟踪生成器、布局、协议、TFT官方工程源及 dist/DWIN_SET 五个正式资源。重复的 BMP、预览、native生成二进制、ZIP在工作区保留，但不重复入库。恢复正式屏可直接使用 Git 中的 dist/DWIN_SET。

## 实际功能边界
内置配方只提供入口；自定义轨迹在主控卡 `/tracks/custom/`，不是屏幕升级卡。采样固件后端尚未开放，页面只说明，不伪造采样成功。整机轨迹仍需实际总装和电机标定后验证，不能只靠格式或 CRC 校验运行。
本次完成的是离线构建与协议验证，未刷屏、未烧录、未驱动电机。验收结果见 COMPATIBILITY_VALIDATION.json 与 dist 中报告。

## Unified action list
Logical pages 0 and 1 show the same paginated list: four built-in actions followed by custom tracks. There are no separate tabs. Selecting an item does not move the arm. Review/start uses the same explicit confirmation flow for both kinds. Current single-motor commissioning firmware does not enable six-axis execution: the screen displays the actual refusal instead of pretending a track ran. Custom files are stored on the controller card under /tracks/custom/, not on the screen update card.

## Final pairing and validation
The unified-list official resources have been regenerated and independently checked (48 pages). `dist/COMPATIBILITY_VALIDATION.json` explicitly reports whether firmware pairing is pending. After committing all verified sources and rebuilding `release/current` from the clean current commit, run `python hmi/gui_v5/native-v5/sources/package_v5.py --pair-firmware`. This rejects an old firmware export or dirty inputs. Copy the final paired artifacts to `release/current/screen` as part of release assembly. No physical screen, motor, or card operations are performed by this script.
