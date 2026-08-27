#ifndef TINYCMD_H
#define TINYCMD_H

#include <stdbool.h>
#include <stdint.h>

#ifndef TINYCMD_MAX_ARGS
    #define TINYCMD_MAX_ARGS 8
#endif

/*
 * Callback contract:
 * cmd_name and argv[i] point into the parser buffer and are valid only inside
 * this callback. Copy them in the application if they need to live longer.
 *
 * The callback runs synchronously from the feed function. When feeding from an
 * ISR, keep the callback short.
 *
 * Arguments after TINYCMD_MAX_ARGS are ignored.
 */
typedef void (*tinycmd_cb_t)(const char *cmd_name, int argc, char *argv[]);

/* 解析器上下文 */
typedef struct
{
    uint8_t *buffer;
    uint16_t max_size;
    uint16_t rx_idx;
    bool wait_sync;
    bool is_overflow;
    tinycmd_cb_t callback;
} tinycmd_ctx_t;

/* 初始化与注入接口 */
int tinycmd_init(tinycmd_ctx_t *cmd_ctx, uint8_t *buf, uint16_t max_size, tinycmd_cb_t cb);
void tinycmd_feed_byte(tinycmd_ctx_t *cmd_ctx, uint8_t byte);
void tinycmd_feed_chunk(tinycmd_ctx_t *cmd_ctx, const uint8_t *data, uint16_t len);

#endif // TINYCMD_H
