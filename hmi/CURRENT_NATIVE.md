# 当前生产触摸屏入口

生产0301协议与原生工程为 `dgus_secure/DWprj.hmi`，对应 `../docs/DGUS_NATIVE_0301.md`。
GUI v2 的两页逻辑继续使用；旧 `gui_v1`、`gui_v2` 预览和0200 VP CSV保留为历史夹具，不能直接作为当前MCU的屏端地址表。

`dgus_native` 是本轮编辑器样本/不完整中间产物，保留便于恢复，不是交付工程，不要下载或合入。

官方DGUS已实际打开正确源并Generate。`dgus_secure/verification` 核对了实际13/14/22：37个普通触控、7个页状态核验辅助控件、26 Unicode文本、11数值；故意损坏资源会被拒绝。
当前屏幕包还缺少已验收的中文字库/背景打包，`dwin_set_complete=false`。主控代码的Host与四构建成功不等于真屏验收。

首次上电步骤见 `../docs/HMI_FIRST_POWERON.md`。默认电机输出禁用，未连接/未握手不接受普通动作；软件停止不能替代硬件急停。
