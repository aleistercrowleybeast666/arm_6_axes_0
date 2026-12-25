# 手机直连版控制板接口（Arm-R9F）

主控选用 STM32G474RET6（LQFP64，512 KiB Flash、128 KiB SRAM），无线协处理器为 ESP32-S3-MINI-1-N8（8 MiB Flash），由 LMR36520ADDAR 从 24 V 逻辑母线降压至 3.3 V。新版 **Arm-R9F** 保留 FDCAN1 并新增非隔离半双工 RS-485 总线（USART3 + THVD2450DGKR），用于混合驱动 CAN FD 关节（J1/J4/J5/J6）与宇树 **GO-M8010-6** 关节电机（J2/J3）。

## 接线与引脚分配（Arm-R9F）

| STM32 引脚 | 连接与用途 |
| --- | --- |
| PA12 / PA11 | `FDCAN1_TX / RX`（AF9）→ U4 `TCAN3413DDFR`（STB 硬接地，常驻正常模式）→ J2（1: `CAN_L`, 2: `CAN_H`）。仲裁 1 Mbit/s，数据 5 Mbit/s。 |
| PB10 / PB11 / PB14 | `USART3_TX / RX / DE`（AF7）→ U5 `THVD2450DGKR`（PB14 硬件 DE 同时控制 DE 与 /RE，R14 复位下拉保持接收，R16 保持 RX 高电平）→ J3（1: `A+`, 2: `B-`）。SW3 可接入 120 Ω 终端电阻。时钟源选用 120 MHz `SYSCLK`（`BRR = 30`），精确 **4 Mbit/s 8N1**，先开 DMA 接收再发送。 |
| PA2 / PA3 | `USART2_TX / RX`（AF7）交叉接 ESP32-S3 的 `IO18 (RX) / IO17 (TX)`，115200 8N1，承载板内控制与 STM32 无线烧录协议。 |
| PA15 / PC10 / PC11 / PC12 / PD2 | 预留四线 SPI3（`CS / SCK / MISO / MOSI`）与 `LINK_RDY`（接 ESP32 `IO48/47/21/16/15`）。当前固件将 `PA15` 置高、`PD2` 下拉、`IO15` 置低保持空闲。 |
| PB5 | `LED_RUN`（高电平点亮蓝色 LED D4）：空闲 1 Hz 慢闪，运行/示教 4 Hz 闪，故障或无线烧录中 10 Hz 快闪。 |
| PF0 / PF1 | 8 MHz 外部晶体（Y1）；PLL 输出 120 MHz SYSCLK，APB1 / FDCAN 为 60 MHz。 |
| PA13 / PA14 / NRST | J4 SWD 调试与恢复接口（1: 3V3 参考, 2: SWDIO, 3: GND, 4: SWCLK, 5: NRST）；独立供电，勿反向供电。 |
| PB0 / PB1 | **Arm-R9F 未连接**（原 J3 许可口已改为 RS-485）。整机急停、断电防坠与重力轴机械支撑由独立外部硬件实现。 |

## 混合六轴电机配置

| 关节 | 总线与协议 | 电机型号 | 默认节点 ID | 备注 |
| --- | --- | --- | --- | --- |
| J1 | FDCAN1（1M / 5M BRS） | mjbots moteus | `1` | 需已标定输出零位（`home_state == 2`） |
| **J2** | **USART3 RS-485（4 Mbit/s DMA）** | **宇树 GO-M8010-6** | **`2`** (`UNITREE_MOTOR_ID_J2`) | 减速比 6.33:1，17 字节指令 / 16 字节反馈，CRC16-CCITT（初值 `0x0000`） |
| **J3** | **USART3 RS-485（4 Mbit/s DMA）** | **宇树 GO-M8010-6** | **`3`** (`UNITREE_MOTOR_ID_J3`) | 减速比 6.33:1，与 J2 共享 RS-485 总线（每 2 ms 轮询一次） |
| J4 | FDCAN1（1M / 5M BRS） | mjbots moteus | `4` | 同 J1 |
| J5 | FDCAN1（1M / 5M BRS） | mjbots moteus | `5` | 同 J1 |
| J6 | FDCAN1（1M / 5M BRS） | mjbots moteus | `6` | 同 J1 |

### 宇树 GO-M8010-6（J2 / J3）控制与保护说明

- **帧格式与校验**：主机下发 `0xFE 0xEE` 开头 17 字节（小端），电机回传 `0xFD 0xEE` 开头 16 字节（小端），末尾 2 字节为 Linux 内核 `crc_ccitt`（多项式 `0x8408`，初值 `0x0000`）。
- **单位换算**：协议量为转子侧，固件按 6.33:1 减速比精确换算至关节侧百分度（`cdeg`）与输出转速（`1e-5 tps`）。
- **工作模式**：
  - 空闲态（`BUS_IDLE`）：发送 `mode = 0`（失能/查询），仅校验温度（`< 85 °C`）、`MError == 0` 与在线状态。
  - 拖动示教（`BUS_TEACH`）：发送 `mode = 1`（FOC 闭环）且 `Kp = 0, Kd = 0, T = 0` 柔顺模式，记录实际位置。
  - 回放与保持（`BUS_PLAY` / `BUS_HOLD`）：发送 `mode = 1` 与目标位置，默认转子侧参考增益 `UNITREE_HOLD_KP_RAW = 1280`（`Kp = 1.0`）、`UNITREE_HOLD_KD_RAW = 64`（`Kd = 0.05`），对应输出端约 `40.1 N·m/rad`，装机时请按实际臂重与载荷复核调整。
- **轮询与故障锁存**：每 1 ms 轮询 1 个 CAN FD 轴（每轴 4 ms 刷新）和 1 个 RS-485 轴（J2/J3 各 2 ms 刷新）。任一轴超时（`> 24 ms`）、CRC 错、`MError != 0`、超温或运行中掉回停止态均立即切回空闲并锁存故障，需复位控制器恢复。
- **零位说明**：GO-M8010-6 为转子单圈绝对值编码器（无输出端双编码器），上电前须确保 J2/J3 机械位置与零位参考一致，运动启动仍强制校验六轴首姿偏差 `≤ 1°`。

## STM32 无线烧录（IAP）与分区布局

Arm-R9F 无 ESP→STM32 的 `BOOT0/NRST` 硬连线，STM32G474RET6（512 KiB Flash）采用板内 USART2 无线 IAP 升级：

- **Bank 1（`0x08000000 .. 0x0803FFFF`，256 KiB）**：运行中应用程序（首次或异常恢复时直接通过 J4 SWD 烧录到 `0x08000000`）。
- **Bank 2（`0x08040000 .. 0x0807FFFF`，256 KiB）**：无线升级暂存区（最大镜像 240 KiB）。
- 升级流程：ESP32 通过密码校验后经 USART2 发送 `OTA_BEGIN / OTA_WRITE / OTA_APPLY`，STM32 停机进入空闲态、写入 Bank 2、校验向量表与 IEEE CRC32、回复成功并刷空串口后，在纯 SRAM（`.ramfunc`）中擦除 Bank 1 并拷贝新固件，完成后自动 `NVIC_SystemReset()`。

## 构建目标

```powershell
cmake --preset consumer-g474
cmake --build --preset consumer-g474
```

- 默认目标 `consumer_g474`（`build/consumer-g474/consumer_g474.{bin,hex,elf}`）：**Arm-R9F 正式固件**（混合 CAN FD + RS-485 GO-M8010-6，外部硬件安全链，支持无线烧录）。
- 只读诊断目标 `consumer_g474_no_j3`（`--target consumer_g474_no_j3`）：混合总线只读轮询，不下发力矩/位置指令，适合首次上电测总线通讯。
