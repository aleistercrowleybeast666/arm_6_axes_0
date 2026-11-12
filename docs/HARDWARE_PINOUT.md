# 触摸屏控制板引脚

2026-10-22：按用户已删除旧面板后的原理图引脚审核表核对，不能用旧固件表反向把硬件加回去。
HMI USART1 由 BSP/hmi_uart.c 管理，CubeMX 不生成第二个同名句柄/IRQ。

| 功能 | 引脚 | 配置 |
|---|---|---|
| HMI USART1 TX/RX | PA9 / PA10 | AF7、115200 8N1、RS232 收发器逻辑侧 HMI_TX_3V3/HMI_RX_3V3 |
| 工程 USART2 TX/RX | PA2 / PA3 | AF7、115200 8N1、HC_MT/HC_MR |
| CAN1 RX/TX | PB8 / PB9 | AF9、1Mbps、外部 CAN 收发器 |
| SDIO D0..D3 | PC8..PC11 | AF12、4-bit |
| SDIO CK/CMD | PC12 / PD2 | AF12 |
| TF detect | PC7 | 低有效输入、内部上拉 |
| HX711 DOUT/SCK | PD8 / PD9 | EXTI9_5 falling / 低初始推挽输出 |
| DCDC power good | PE2 | 无拉输入；业务暂未使用 |
| SWDIO/SWCLK | PA13 / PA14 | SWD |
| HSE | PH0 / PH1 | 8MHz，SYSCLK168MHz，APB1/2=42/84MHz |

已移除的功能脚 PB10/PB11、PA6/PA7、PC4、PE9/PE10/PE11 不再由应用初始化、采样、计数或触发中断。
不再初始化 I2C2/TIM3，EXTI15_10 实体软件停分发移除；保留 TIM1 HAL tick、SDIO DMA 和 HX711 EXTI9_5。
CAN、SDIO DMA、HX711、USART1/2 中断数值优先级不高于 RTOS 屏蔽阈值（数值 >=5）；TIM1 tick=15，SVC=0。
MCU 引脚为逻辑电平接口，RS232 线不能直接接 MCU。软件停止不是硬件急停，急停电气回路另行验收。
本轮仅软件编译和离线验证，未操作硬件或改动原理图。
