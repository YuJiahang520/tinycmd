#include "tinycmd.h"

#include <stddef.h>

int tinycmd_init(tinycmd_ctx_t *cmd_ctx, uint8_t *buf, uint16_t max_size, tinycmd_cb_t cb, void *user)
{
    if (!cmd_ctx || !buf || max_size < 2u)
    {
        return -1;
    }

    cmd_ctx->user = user;
    cmd_ctx->buffer = buf;
    cmd_ctx->max_size = max_size;
    cmd_ctx->rx_idx = 0u;
    cmd_ctx->wait_sync = true;
    cmd_ctx->is_overflow = false;
    cmd_ctx->callback = cb;

    return 0;
}

void tinycmd_reset(tinycmd_ctx_t *cmd_ctx)
{
    if (!cmd_ctx)
    {
        return;
    }

    cmd_ctx->rx_idx = 0u;
    cmd_ctx->wait_sync = true;
    cmd_ctx->is_overflow = false;
}

/**
 * @brief 零拷贝、零 libc 依赖的原地参数切割与回调分发
 */
static void dispatch_cmd(tinycmd_ctx_t *cmd_ctx, uint16_t frame_len)
{
    int argc = 0;
#if TINYCMD_MAX_ARGS > 0
    char *argv[TINYCMD_MAX_ARGS];
#else
    char *argv[1] = {NULL};
#endif
    char *p = (char *)cmd_ctx->buffer;
    char *cmd_name = p;

    /* 补齐整帧字符串结束符 */
    cmd_ctx->buffer[frame_len] = (uint8_t)'\0';

    /* 查找命令名后的第一个逗号或末尾 */
    while (*p != '\0' && *p != ',')
    {
        p++;
    }

    /* 若存在逗号，则按逗号原地切割参数 */
    if (*p == ',')
    {
        *p = '\0';
        p++;

#if TINYCMD_MAX_ARGS > 0
        while (argc < TINYCMD_MAX_ARGS)
        {
            argv[argc++] = p;

            while (*p != '\0' && *p != ',')
            {
                p++;
            }

            if (*p == '\0')
            {
                break;
            }

            *p = '\0';
            p++;
        }
#endif
    }

    /* 命令名非空且存在回调时触发调用 */
    if (cmd_name[0] != '\0' && cmd_ctx->callback != NULL)
    {
        cmd_ctx->callback(cmd_ctx->user, cmd_name, argc, argv);
    }
}

void tinycmd_feed_byte(tinycmd_ctx_t *cmd_ctx, uint8_t byte)
{
    if (!cmd_ctx || !cmd_ctx->buffer || cmd_ctx->max_size < 2u)
    {
        return;
    }

    /* 抢占式同步：任何时候收到 '$' 都立即开始新帧 */
    if (byte == (uint8_t)'$')
    {
        cmd_ctx->rx_idx = 0u;
        cmd_ctx->wait_sync = false;
        cmd_ctx->is_overflow = false;
        return;
    }

    /* 未同步前丢弃所有非 '$' 噪声 */
    if (cmd_ctx->wait_sync)
    {
        return;
    }

    /* '\r' 或 '\n' 均视为帧结束符 */
    if (byte == (uint8_t)'\r' || byte == (uint8_t)'\n')
    {
        bool valid_frame = (cmd_ctx->rx_idx > 0u) && !cmd_ctx->is_overflow;
        uint16_t frame_len = cmd_ctx->rx_idx;

        /* 先复位状态机再执行回调，避免状态残留 */
        cmd_ctx->wait_sync = true;
        cmd_ctx->rx_idx = 0u;
        cmd_ctx->is_overflow = false;

        if (valid_frame)
        {
            dispatch_cmd(cmd_ctx, frame_len);
        }
        return;
    }

    /* ASCII 文本帧不允许内嵌 NUL 字节，收到 0x00 视作异常帧并立即丢弃 */
    if (byte == 0u)
    {
        cmd_ctx->wait_sync = true;
        cmd_ctx->rx_idx = 0u;
        cmd_ctx->is_overflow = false;
        return;
    }

    /* 正常字符入队，预留 1 字节给末尾 '\0' */
    if (!cmd_ctx->is_overflow)
    {
        if ((uint32_t)cmd_ctx->rx_idx + 1u < (uint32_t)cmd_ctx->max_size)
        {
            cmd_ctx->buffer[cmd_ctx->rx_idx++] = byte;
        }
        else
        {
            cmd_ctx->is_overflow = true;
        }
    }
}

void tinycmd_feed_chunk(tinycmd_ctx_t *cmd_ctx, const uint8_t *data, uint16_t len)
{
    if (!cmd_ctx || !data || len == 0u)
    {
        return;
    }

    for (uint16_t i = 0u; i < len; i++)
    {
        tinycmd_feed_byte(cmd_ctx, data[i]);
    }
}
