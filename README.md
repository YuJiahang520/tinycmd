# tinycmd

> 一个轻量级、零拷贝、零动态内存、零 libc 依赖的 C99 串口命令解析器与可选命令分发引擎，适用于 MCU、Bootloader、RTOS 和工业控制设备。

## 简介

`tinycmd` 采用**两层解耦架构**：

1. **核心解析层（[src/tinycmd.h](src/tinycmd.h) / [src/tinycmd.c](src/tinycmd.c)）**
   纯标准 ISO C99，仅依赖 `<stdint.h>`、`<stdbool.h>`、`<stddef.h>`，零 `malloc`、零 libc 依赖、零编译器扩展。负责帧同步、原地零拷贝参数切割、溢出保护与状态机恢复。
2. **可选命令分发层（[src/tinycmd_dispatch.h](src/tinycmd_dispatch.h) / [src/tinycmd_dispatch.c](src/tinycmd_dispatch.c)）**
   同样零 libc 依赖，提供两种命令分发方式：
   - **静态命令表（`tinycmd_table_callback` / `tinycmd_dispatch_table`）**：100% 纯 C99，任何编译器开箱即用，无需修改链接脚本；
   - **编译期自定义段自动注册（`TINYCMD_EXPORT` / `tinycmd_execute` / `tinycmd_export_callback`）**：类似 RT-Thread / Linux 的去中心化命令注册，自动支持 Windows（MinGW/MSVC）、Linux ELF、macOS 与嵌入式 MCU（GCC/Clang/ARM Compiler 6），并提供 `tinycmd_foreach_export()` 方便实现 `$HELP`。

典型应用场景：

- Bootloader 升级命令
- 串口 CLI（Command Line Interface）
- 工业设备调试接口与产线测试（Factory Test）
- MCU 与上位机通信 / UART DMA 数据解析

---

## 核心特性

- **零动态内存**：所有缓冲区由调用方提供，无 `malloc/free`。
- **零拷贝解析**：`cmd_name` 与 `argv[]` 直接指向接收缓冲区，原地替换 `,` 为 `'\0'`。
- **纯 C99 与零 libc 依赖**：核心层与分发层均不依赖 `strtok()`、`strcmp()`、`atoi()`，且兼容 C++（`extern "C"`）。
- **多实例隔离**：全链路透传 `void *user` 上下文指针，多路 UART / USB CDC 可复用同一套回调。
- **健壮的状态机**：支持半包、粘包、`\r`/`\n`/`\r\n`、`$` 抢占式重同步、内嵌 `0x00` 异常帧拒收以及缓冲区溢出自动恢复。

---

## 目录结构

```text
tinycmd/
├── src/
│   ├── tinycmd.h              # 核心解析器接口（纯 C99）
│   ├── tinycmd.c              # 核心状态机与原地切割实现
│   ├── tinycmd_dispatch.h     # 可选命令分发与 TINYCMD_EXPORT 接口
│   └── tinycmd_dispatch.c     # 静态表与跨平台自定义段查表实现
├── examples/
│   ├── pc_terminal.c          # PC 交互式终端示例（演示 TINYCMD_EXPORT 与 $HELP）
│   └── stm32_hal_uart.c       # STM32 HAL 串口示例（ISR + SPSC RingBuffer + 主循环解析）
├── tests/
│   ├── test_tinycmd.c         # 全面单元测试与确定性 Fuzz 测试套件
│   └── test_dispatch_extra.c  # 跨翻译单元 TINYCMD_EXPORT 验证
├── main.c                     # 测试运行入口（透传退出码）
└── CMakeLists.txt             # CMake 构建配置（tinycmd 库 / CTest / 示例）
```

---

## 协议格式

协议采用 ASCII 文本格式：

```text
$CMD,arg1,arg2,arg3\r
$CMD,arg1,arg2\n
$CMD,arg1,arg2\r\n
```

| 符号 | 说明 |
|------|------|
| `$` | 帧起始符（任何时刻收到都会立即抢占并重同步） |
| `,` | 参数分隔符（连续逗号保留空参数 `""`） |
| `\r` 或 `\n` | 帧结束符（`\r\n` 仅触发一次回调） |
| `0x00` | 非法内嵌 NUL 字节，触发异常帧丢弃并等待下一个 `$` |

示例解析结果：

| 输入 | `cmd_name` | `argc` | `argv` |
|------|------------|--------|--------|
| `$LED,1\r` | `"LED"` | `1` | `["1"]` |
| `$RESET\r` | `"RESET"` | `0` | 无 |
| `$CMD,1,,3\r` | `"CMD"` | `3` | `["1", "", "3"]` |
| `noise$HALF$OK\r` | `"OK"` | `0` | 无 |

---

## 快速开始

### 方式 1：仅使用核心解析器（自定义回调）

```c
#include "tinycmd.h"
#include <stdio.h>

static uint8_t cmd_buffer[256];
static tinycmd_ctx_t cmd_ctx;

static void on_cmd(void *user, const char *cmd_name, int argc, char *argv[])
{
    (void)user;
    printf("CMD=%s\n", cmd_name);
    for (int i = 0; i < argc; i++)
    {
        printf("ARG[%d]=%s\n", i, argv[i]);
    }
}

void app_init(void)
{
    tinycmd_init(&cmd_ctx, cmd_buffer, (uint16_t)sizeof(cmd_buffer), on_cmd, NULL);
}

/* 字节流或 DMA 块喂入 */
void on_uart_rx(const uint8_t *data, uint16_t len)
{
    tinycmd_feed_chunk(&cmd_ctx, data, len);
}
```

### 方式 2：使用静态命令表（零链接脚本依赖，全编译器通用）

```c
#include "tinycmd.h"
#include "tinycmd_dispatch.h"

static void cmd_led(void *user, const char *cmd_name, int argc, char *argv[]) { /* ... */ }
static void cmd_unknown(void *user, const char *cmd_name, int argc, char *argv[]) { /* ... */ }

static const tinycmd_entry_t s_cmds[] = {
    {"LED", cmd_led, "Control LED: $LED,<0|1>"},
};

static tinycmd_table_t s_table = {
    s_cmds,
    sizeof(s_cmds) / sizeof(s_cmds[0]),
    NULL,        /* 透传给各命令的 user 指针 */
    cmd_unknown, /* 未命中命令时的兜底回调（可为 NULL） */
};

void app_init(void)
{
    tinycmd_init(&cmd_ctx, cmd_buffer, (uint16_t)sizeof(cmd_buffer), tinycmd_table_callback, &s_table);
}
```

### 方式 3：使用 `TINYCMD_EXPORT` 编译期自动注册

```c
#include "tinycmd.h"
#include "tinycmd_dispatch.h"

static void cmd_led(void *user, const char *cmd_name, int argc, char *argv[]) { /* ... */ }

TINYCMD_EXPORT(LED, cmd_led, "Control LED: $LED,<0|1>");
/* 命令名含非 C 标识符字符时可使用 TINYCMD_EXPORT_NAMED */
TINYCMD_EXPORT_NAMED(sys_ver, "sys.ver", cmd_ver, "Query firmware version");

/* 直接绑定内置回调（或自定义包装函数调用 tinycmd_execute 处理未知命令） */
void app_init(void *app_ctx)
{
    tinycmd_init(&cmd_ctx, cmd_buffer, (uint16_t)sizeof(cmd_buffer), tinycmd_export_callback, app_ctx);
}
```

#### 嵌入式 ELF 链接脚本配置（仅使用 `TINYCMD_EXPORT` 时）

桌面 Linux / macOS / Windows（MinGW & MSVC）下无需修改链接脚本。
在嵌入式 MCU（STM32 / RISC-V + GNU `ld` 且开启 `--gc-sections`）中，请在 `.ld` 文件的 `.rodata` 段内加入：

```ld
. = ALIGN(4);
__start_tinycmd_tab = .;
KEEP(*(tinycmd_tab))
__stop_tinycmd_tab = .;
```

若习惯使用排序段锚点模式，可定义 `-DTINYCMD_EXPORT_USE_ANCHORS` 并在 `.ld` 中使用 `KEEP(*(SORT(.tinycmd_tab.*)))`。
若目标平台不支持自定义段，可定义 `-DTINYCMD_ENABLE_EXPORT=0` 仅保留静态命令表。

> 注意：若将包含 `TINYCMD_EXPORT` 的模块打入 `.a` 静态库且未直接引用其符号，链接时需对该库使用 `--whole-archive`（或直接以目标文件形式参与链接）。

---

## API 速览

### 核心解析层（[tinycmd.h](src/tinycmd.h)）

- `int tinycmd_init(tinycmd_ctx_t *cmd_ctx, uint8_t *buf, uint16_t max_size, tinycmd_cb_t cb, void *user)`
  初始化上下文；`max_size` 至少为 2（预留 1 字节给末尾 `'\0'`），成功返回 `0`，非法参数返回 `-1`。
- `void tinycmd_reset(tinycmd_ctx_t *cmd_ctx)`
  主动丢弃当前半包并复位状态机回等待 `$` 状态。
- `void tinycmd_feed_byte(tinycmd_ctx_t *cmd_ctx, uint8_t byte)`
  按单字节喂入数据流。
- `void tinycmd_feed_chunk(tinycmd_ctx_t *cmd_ctx, const uint8_t *data, uint16_t len)`
  按连续数据块喂入数据流。

### 分发层（[tinycmd_dispatch.h](src/tinycmd_dispatch.h)）

- `int tinycmd_dispatch_table(const tinycmd_entry_t *entries, size_t count, void *user, const char *cmd_name, int argc, char *argv[])`
- `void tinycmd_table_callback(void *user, const char *cmd_name, int argc, char *argv[])`
- `TINYCMD_EXPORT(name, function, description)` / `TINYCMD_EXPORT_NAMED(id, name_str, function, description)`
- `int tinycmd_execute(void *user, const char *cmd_name, int argc, char *argv[])`
- `void tinycmd_export_callback(void *user, const char *cmd_name, int argc, char *argv[])`
- `void tinycmd_foreach_export(tinycmd_iter_cb_t iter, void *user)` / `size_t tinycmd_export_count(void)`

---

## 构建与测试

使用 CMake 构建库、单元测试与 PC 示例：

```bash
cmake -S . -B build -G Ninja
cmake --build build
ctest --test-dir build --output-on-failure
```

运行 PC 交互终端示例：

```bash
./build/pc_terminal
```

测试套件（58 项断言）覆盖：
- 基础无参/单参/多参解析、空参数与连续逗号、空命令拦截
- `\r` / `\n` / `\r\n` / `\n\r` 单次触发验证
- 噪声过滤、`$` 抢占重同步、`tinycmd_reset()`
- 缓冲区溢出、溢出中途 `$` 抢占、精确 `max_size - 1` / `max_size` / `max_size == 2` 边界
- `TINYCMD_MAX_ARGS` 截断与末参数封口验证
- `feed_chunk` 跨块拼帧、单块多帧逐帧校验、`len == 0`
- 多上下文 `user` 指针隔离、内嵌 `0x00` 异常帧拒收与恢复
- 静态表分发（含 `on_unknown`）、`TINYCMD_EXPORT` 跨翻译单元自动注册与遍历
- 1000 帧连续压力测试 + 20,000 字节确定性模糊测试（Fuzz）

---

## 内存占用与注意事项

| 项目 | 32-bit MCU | 64-bit 主机 |
|------|------------|-------------|
| `tinycmd_ctx_t` | 20 Bytes | 32 Bytes |
| `tinycmd_entry_t`（Flash） | 12 Bytes（段内指针 +4B） | 24 Bytes（段内指针 +8B） |
| 命令接收缓冲区 | 用户自定义 | 用户自定义 |
| 动态内存 | 0 | 0 |

注意事项：

1. `cmd_name` 与 `argv[]` 指向接收缓冲区，仅在当前回调期间有效；如需跨回调保存请自行拷贝。
2. 回调在 `tinycmd_feed_*()` 内同步执行。**切勿在 UART 中断回调里直接调用阻塞发送（如 `HAL_UART_Transmit`）**，应参考 [examples/stm32_hal_uart.c](examples/stm32_hal_uart.c) 使用 RingBuffer 将中断接收与主循环解析解耦。
3. 可通过 `-DTINYCMD_MAX_ARGS=N` 按需调整单条命令最大参数数量（默认 `8`，支持设为 `0`）。

---

## License

本项目采用 [MIT License](LICENSE) 开源，可自由用于个人、学习及商业/工业项目。
