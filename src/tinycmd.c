#include "tinycmd.h"
#include <stddef.h>

int tinycmd_init(tinycmd_ctx_t *cmd_ctx, uint8_t *buf, uint16_t max_size, tinycmd_cb_t cb)
{
    if (!cmd_ctx || !buf || max_size < 2)
        return -1;

    cmd_ctx->buffer = buf;
    cmd_ctx->max_size = max_size;
    cmd_ctx->rx_idx = 0;
    cmd_ctx->wait_sync = true;
    cmd_ctx->is_overflow = false;
    cmd_ctx->callback = cb;
    return 0;
}

/**
 * @brief 零拷贝、零C库的原地参数切割
 */
static void dispatch_cmd(tinycmd_ctx_t *cmd_ctx)
{
    int argc = 0;
    char *argv[TINYCMD_MAX_ARGS];
    char *cmd_name = NULL;

    // 手动补'\0'
    cmd_ctx->buffer[cmd_ctx->rx_idx] = '\0';
    char *p = (char *)cmd_ctx->buffer;

    // 提取指令名
    cmd_name = p;

    // 寻找第一个逗号或者字符串末尾
    while (*p != '\0' && *p != ',')
    {
        p++;
    }

    // 提取参数
    if (*p == ',')
    {
        *p = '\0'; // 将第一个逗号替换为结束符，斩断指令名
        p++;       // 指针挪到第一个参数的首字母

        while (argc < TINYCMD_MAX_ARGS)
        {
            argv[argc++] = p; // 记录参数起始指针 (哪怕此时 p 直接指向 '\0')

            // 找下一个逗号，或者寻找末尾
            while (*p != '\0' && *p != ',')
            {
                p++;
            }

            if (*p == '\0')
            {
                break; // 已经到了整句结尾，完美退出
            }
            else if (*p == ',')
            {
                *p = '\0'; // 斩断当前参数
                p++;       // 挪到下一个参数首字母
            }
        }
    }

    // 执行回调
    if (cmd_name[0] != '\0' && cmd_ctx->callback)
    {
        cmd_ctx->callback(cmd_name, argc, argv);
    }
}

/**
 * @brief 注入函数，放在中断或线程中按字节注入
 */
void tinycmd_feed_byte(tinycmd_ctx_t *cmd_ctx, uint8_t byte)
{
    if (!cmd_ctx || !cmd_ctx->buffer)
        return;

    // 抢占式同步，收到$即重新开始处理
    if (byte == '$')
    {
        cmd_ctx->rx_idx = 0;
        cmd_ctx->wait_sync = false;
        cmd_ctx->is_overflow = false;
        return;
    }

    // 未收到$无需处理
    if (cmd_ctx->wait_sync)
        return;

    // \r 或 \n 都可以作为结束信号
    if (byte == '\r' || byte == '\n')
    {
        // 命令长度不为0且没有溢出才处理
        if (cmd_ctx->rx_idx > 0 && !cmd_ctx->is_overflow)
        {
            dispatch_cmd(cmd_ctx);
        }

        // 处理完成后等待下一个$
        cmd_ctx->wait_sync = true;

        return;
    }

    // 正常字符入队
    if (!cmd_ctx->is_overflow)
    {
        // 留出最后一个字节给最终的 '\0'
        if (cmd_ctx->rx_idx < (cmd_ctx->max_size - 1))
        {
            cmd_ctx->buffer[cmd_ctx->rx_idx++] = byte;
        }
        else
        {
            cmd_ctx->is_overflow = true;
        }
    }
}

/**
 * @brief 一次性注入一段数据块 (适用于 DMA 或 RTOS 队列读取)
 * @param data 连续数据缓冲区的指针
 * @param len  本次收到的数据总长度
 */
void tinycmd_feed_chunk(tinycmd_ctx_t *cmd_ctx, const uint8_t *data, uint16_t len)
{
    if (!cmd_ctx || !data || len == 0) return;
    
    for (uint16_t i = 0; i < len; i++)
    {
        tinycmd_feed_byte(cmd_ctx, data[i]);
    }
}
