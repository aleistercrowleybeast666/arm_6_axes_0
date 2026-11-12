# 八页开发者屏端工程（源工程，尚不能直接 TF 下载）

基于 2026-11-02 原 secure0301 DGUS 工程增加 page7 开发者。
8 页、48 业务触控（含每页 STOP）、8 页证明 helper、39 Unicode 文本、11 数值字段。原七页保留。

开发者入口 0x70；退出 71、前后轴72/73、Kp减加74/75、Kd减加76/77、暂存RAM78、丢弃79。显示控制位17..26，安全动作授权位20..29，二者不是同一个mask。

## 当前状态
原生源静态校验通过。官方编辑器启动接口等待约452秒未完成，尚未 Generate 新13/14.bin，也未生成含8页的新32.ICL。因此本目录不是可直接下载的DWIN_SET。未用旧7页资源冒充新版本。
DWIN_SET下BMP是编辑器源图，23号字库来自原工程。没有改CFG或屏内核。

## 官方工具下一步
用DGUS V7.651打开DWprj.hmi，确认8页（0..7）、开发者页与各页STOP，然后Generate配置并制作包含0..7页的32.ICL。保持原屏型号/串口设置，CRC匹配配套MCU。
完成后运行：
python sources/verify_native_resources.py --project . --gui-root source_design --compiled
再核对字库/ICL及实屏行为。编译验证通过不等于硬件验收。

## 可复现源
python sources/generate_native.py --sample sources/templates/00_fe08_unicode_numeric.tft --blank sources/templates/DWprj.tft --gui-root source_design --output .
python sources/verify_native_resources.py --project . --gui-root source_design

MCU专用secure0301协议：FE08 24字节到VP5600，源6000+action*20h，按下+10h，释放执行；STOP源60A0。显示VP700A+row*30h，状态750A；第7页也带E0页证明helper。不得用旧0200固件搭配。
开发者参数只暂存RAM，不发CAN，不是已生效电机PID，无Ki，重启清空。详见上层README。
