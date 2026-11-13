麟巧 GUI v5，上屏资源仅在五项官方资源及验证报告齐全后可使用。
将本包 DWIN_SET 完整文件夹复制至已准备好的屏幕 TF 卡根目录。断电插卡，上电等待屏幕下载完成，再断电拔卡、重新上电。不得在下载中断电。
必须配套主仓 single-pid-gui 固件；不能混用旧 v4 或旧单轴控制固件。
主控先通过串口完成单电机 RAM config，屏幕在单轴调试页分步准备、确认净空参考、使能、运行。准备会卸力，须先支撑负载。仅限独立单电机调试；未完成实际机械臂标定。
PID 编辑与运行分离，无自动调参。自定义轨迹读取主控本地卡，录制尚未实现，不会伪报成功。
本包只完成离线与官方编译验证，未上屏、未烧录主控、未进行实机运动验证。停止请求不等同于物理即时停机，调试须具备独立断电。

Unified library: built-in and custom tracks share the same three-row paginated list and review/start entry. Only custom tracks may be deleted. Six-axis execution still requires real controller readiness and is not enabled by a visible button. Check COMPATIBILITY_VALIDATION.json before pairing this screen package with firmware.
