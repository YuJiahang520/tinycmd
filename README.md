# tinycmd

> 一个轻量级、零拷贝、零动态内存的串口命令解析器，适用于 MCU、Bootloader、RTOS 和工业控制设备。

## 简介

tinycmd 是一个基于状态机（State Machine）的串口命令解析模块，用于将连续的字节流解析为命令（Command）和参数（Arguments）。

模块采用**零动态内存（No malloc）**、**零拷贝参数切割（Zero-Copy）**以及**抢占式同步（Resync）**设计，可直接运行于 STM32、RISC-V、裸机、FreeRTOS、RT-Thread 等嵌入式平台。

典型应用场景：

- Bootloader 升级命令
- 串口 CLI（Command Line Interface）
- 工业设备调试接口
- 产线测试（Factory Test）
- MCU 与上位机通信
- UART DMA 数据解析

---

## 特性

- **零动态内存**：所有缓冲区由用户提供，无 `malloc/free`。
- **零拷贝解析**：参数直接指向接收缓冲区，不进行字符串复制。
- **状态机解析**：支持连续字节流、半包、粘包解析。
- **抢占式同步**：收到新的 `$` 后立即重新同步。
- **自动恢复**：缓冲区溢出后自动恢复至下一帧。
- **无 libc 依赖**：协议层不依赖 `strtok()`、`atoi()` 等函数。
- **高可移植性**：仅依赖 `stdint.h` 和 `stdbool.h`。

---

# 协议格式

协议采用 ASCII 文本格式。

```
$CMD,arg1,arg2,arg3\r
```

或

```
$CMD,arg1,arg2\n
```

其中：

| 符号 | 说明 |
|------|------|
| `$` | 帧起始符 |
| `,` | 参数分隔符 |
| `\r` 或 `\n` | 帧结束符 |

例如：

```
$LED,1\r
$RESET\r
$SET,100,200,300\r
```

解析结果：

| 输入 | cmd_name | 参数 |
|------|----------|------|
| `$LED,1\r` | `LED` | `1` |
| `$RESET\r` | `RESET` | 无 |
| `$SET,100,200,300\r` | `SET` | `100` `200` `300` |

---

# 工作流程

整个解析流程如下：

```
等待 '$'
    │
    ▼
开始缓存数据
    │
    ▼
持续接收字符
    │
    ▼
遇到 '\r' 或 '\n'
    │
    ▼
缓冲区末尾补 '\0'
    │
    ▼
原地切割参数（Zero-Copy）
    │
    ▼
调用用户回调
```

整个过程中不会发生任何字符串复制。

例如：

原始缓冲区：

```
LED,100,200
```

解析后缓冲区变为：

```
LED\0100\0200\0
```

此时：

- `cmd_name → "LED"`
- `argv[0] → "100"`
- `argv[1] → "200"`

所有参数均直接指向接收缓冲区。

---

# 快速开始

## 1. 创建缓冲区

```c
static uint8_t cmd_buffer[256];
static tinycmd_ctx_t cmd_ctx;
```

## 2. 实现回调

```c
void tiny_cmd_cb(const char *cmd_name, int argc, char *argv[])
{
    printf("CMD=%s\n", cmd_name);

    for (int i = 0; i < argc; i++)
    {
        printf("ARG[%d]=%s\n", i, argv[i]);
    }
}
```

## 3. 初始化解析器

```c
tinycmd_init(
    &cmd_ctx,
    cmd_buffer,
    sizeof(cmd_buffer),
    tiny_cmd_cb);
```

## 4. 注入串口数据

### 单字节接收

适用于 UART 中断。

```c
tinycmd_feed_byte(&cmd_ctx, byte);
```

### DMA 或连续缓冲区

```c
tinycmd_feed_chunk(&cmd_ctx, data, len);
```

内部仍然使用统一状态机，因此解析行为完全一致。

---

# API 说明

## tinycmd_init()

初始化解析器。

```c
int tinycmd_init(
    tinycmd_ctx_t *cmd_ctx,
    uint8_t *buf,
    uint16_t max_size,
    tinycmd_cb_t cb);
```

参数说明：

| 参数 | 说明 |
|------|------|
| `cmd_ctx` | 解析器对象 |
| `buf` | 用户提供缓冲区 |
| `max_size` | 缓冲区大小 |
| `cb` | 命令解析完成回调 |

返回值：

| 返回值 | 说明 |
|--------|------|
| `0` | 初始化成功 |
| `-1` | 参数错误 |

---

## tinycmd_feed_byte()

注入单个字节。

```c
void tinycmd_feed_byte(tinycmd_ctx_t *cmd_ctx, uint8_t byte);
```

适用于：

- UART 中断
- 字节流解析

---

## tinycmd_feed_chunk()

注入连续数据。

```c
void tinycmd_feed_chunk(
    tinycmd_ctx_t *cmd_ctx,
    const uint8_t *data,
    uint16_t len);
```

适用于：

- UART DMA
- RTOS 消息队列
- USB CDC
- 上位机模拟输入

---

# 状态机设计

解析器内部维护三个核心状态：

| 状态 | 作用 |
|------|------|
| `wait_sync` | 等待新的 `$` |
| `rx_idx` | 当前缓冲区写入位置 |
| `is_overflow` | 缓冲区溢出标志 |

状态切换逻辑如下：

| 收到数据 | 行为 |
|----------|------|
| `$` | 立即重新同步 |
| 普通字符 | 写入缓冲区 |
| `,` | 继续缓存 |
| `\r/\n` | 触发解析 |
| 缓冲区满 | 进入 Overflow |

---

# 抢占式同步（Resync）

这是 tinycmd 的核心设计之一。

例如：

```
abcdef123$LED,1\r
```

前面的垃圾数据会被全部丢弃，仅解析：

```
LED,1
```

再例如：

```
$ABC,123$RESET\r
```

收到第二个 `$` 后：

- 放弃未完成的 `ABC`
- 立即开始解析 `RESET`

这种机制能够快速恢复：

- 丢字节
- 串口干扰
- 半包错误
- 通信异常

无需依赖超时机制。

---

# Buffer Overflow 处理

当接收数据超过缓冲区容量时：

1. 停止继续写入；
2. 标记 Overflow；
3. 丢弃当前帧剩余数据；
4. 等待下一次 `\r/\n`；
5. 自动恢复同步。

例如：

```
$AAAAAAAAAAAA...(超长)...AAAA\r
```

模块不会发生：

- 数组越界
- 内存覆盖
- 非法回调

随后仍可正常解析下一条命令：

```
$RECOVER,1\r
```

---

# 参数解析

参数使用逗号分隔。

例如：

```
$SET,100,200,300\r
```

回调收到：

```c
cmd_name = "SET"

argc = 3

argv[0] = "100"
argv[1] = "200"
argv[2] = "300"
```

连续逗号会保留空参数。

例如：

```
$CMD,1,,3\r
```

解析结果：

```text
argv[0] = "1"
argv[1] = ""
argv[2] = "3"
```

协议层不会主动转换数据类型，参数内容保持原始字符串，由应用层决定如何处理。

---

# 设计原则

tinycmd 坚持协议层职责单一。

协议层负责：

- 帧同步
- 参数切割
- 状态管理
- 边界保护

协议层不负责：

- 字符串转整数
- 参数合法性检查
- 命令分发
- 业务逻辑

例如：

```c
void cmd_led(int argc, char *argv[])
{
    int value = atoi(argv[0]);
}
```

参数转换建议放在应用层完成，使协议模块保持通用性。

---

# 内存占用

解析器本身仅包含少量状态变量。

| 项目 | 大小 |
|------|------|
| `tinycmd_ctx_t` | 约 12~16 Bytes（与编译器有关） |
| 命令缓冲区 | 用户自定义 |
| 动态内存 | 0 |

适用于 RAM 较小的 MCU。

---

# 测试覆盖

项目已覆盖以下测试场景：

- 普通命令
- 无参数命令
- 多参数命令
- 半包解析
- 粘包解析
- 噪声恢复
- 抢占同步
- CR/LF/CRLF
- Buffer Overflow
- Overflow 恢复
- 最大参数数量
- 空参数解析
- 特殊字符串
- 连续数据流解析

建议后续继续增加：

- Fuzz（随机数据）测试
- 长时间压力测试
- 多平台 CI 自动测试

---

# 注意事项

1. `cmd_name` 与 `argv[]` 指向内部解析缓冲区，仅在当前回调期间有效。
2. 如需长期保存参数，请由应用层自行复制。
3. 缓冲区至少应能容纳完整的一条命令，并预留一个字节用于 `'\0'`（模块内部已自动处理）。
4. 建议根据实际协议长度合理配置缓冲区大小。

---

# License

可自由用于个人项目、学习项目及工业项目。

建议在修改协议行为后同步完善回归测试，以确保状态机行为保持一致。