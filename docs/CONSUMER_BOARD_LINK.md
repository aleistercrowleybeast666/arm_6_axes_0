# G474 与 ESP32-S3 的板内链路 v2

USART2 115200 8N1（G474 `PA2/PA3` ↔ ESP32-S3 `IO18/IO17`），单一 ESP 请求者，G474 主循环解析完整帧。以下均为小端。帧依次包含 `a6 43 02`、一字节命令、两字节负载长度、四字节 G474 本次上电标识、四字节请求号、负载、四字节 IEEE CRC32。响应命令为原命令 OR 0x80，回显请求号。CRC、帧长、版本或超时的分片校验失败时丢弃帧。

请求时在状态命令中使用 `boot = 0` 发现 G474 上电标识。其他请求必须匹配当前 `boot`。每份响应前 20 字节依次为命令结果、运动状态、能力位、运动结果（各一字节），以及样本数、文件字节数、机械模型 ID、操作所有者编号（各四字节）。能力位定义：

- 位 0（`1`）：`MOTION_WIRE_EXECUTE`（可执行动作）
- 位 1（`2`）：`MOTION_WIRE_TEACH`（可拖动示教）
- 位 2（`4`）：`MOTION_WIRE_OTA_STM`（支持通过板内链路无线烧录 STM32 Flash）

枚举取值见 [motion_program.h](../Consumer/motion_program.h)。

| 命令 | 请求负载 | 效果 |
| --- | --- | --- |
| 1 `STATUS` | `u32 owner` | 读状态。匹配当前 boot 和 owner 时可延长正在执行的操作租约。 |
| 2 `BEGIN` | `u32 size` | 准备在 RAM 接收动作文件，可替换先前中断的上传。 |
| 3 `WRITE` | `u32 offset` + 最多 256 字节 | 只接受有序数据及字节一致的重复块。 |
| 4 `COMMIT` | 空 | 校验 A6TR、模型、每轴限位与轨迹变化率，准备就绪。 |
| 5 `START` | `u32 新 owner` | 检查许可、实际首姿、反馈和六轴驱动器状态后开始回放。 |
| 6 `STOP` | `u32 当前 owner` | 请求六轴受控保持并查询回包。 |
| 7 `TEACH_START` | `u32 新 owner` | 进入拖动示教并定时采样。 |
| 8 `TEACH_FINISH` | `u32 当前 owner` | 冻结当前录制并请求保持。 |
| 9 `READ` | `u32 offset, u32 count` | 读取已冻结文件，最多 256 字节，追加在响应状态块之后。 |
| 10 `OTA_BEGIN` | `u32 size, u32 crc32` | 运动空闲时切入空闲态，擦除 G474 Bank 2（`0x08040000`）暂存区。 |
| 11 `OTA_WRITE` | `u32 offset` + 最多 256 字节 | 以 64 位双字写入暂存区，支持同内容幂等重传。 |
| 12 `OTA_APPLY` | `u32 size, u32 crc32` | 校验暂存区向量表与整包 CRC32，回复 OK 并刷空串口后，在 SRAM（`.ramfunc`）拷入 Bank 1 并自动复位。 |

每次新操作使用递增 owner，拒绝历史启动。ESP 约每 200 ms 维持板内心跳；超过 1.2 秒未收到所属操作的心跳时，G474 请求保持。运动进行期间（`PLAYING` / `TEACHING`）所有 `OTA_*` 命令均返回 `MOTION_PROGRAM_BUSY`。

[线协议头](../Consumer/motion_wire.h) · [无线接口](CONSUMER_WIRELESS_V1.md)
