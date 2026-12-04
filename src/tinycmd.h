#ifndef TINYCMD_H
#define TINYCMD_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 单条命令允许解析的最大参数个数（不含命令名本身）
 *
 * 可在包含本头文件之前或通过编译宏 -DTINYCMD_MAX_ARGS=N 覆盖。
 */
#ifndef TINYCMD_MAX_ARGS
    #define TINYCMD_MAX_ARGS 8
#endif

/**
 * @brief 命令解析完成回调函数类型
 *
 * 回调契约：
 * 1. cmd_name 与 argv[i] 直接指向解析器内部缓冲区（零拷贝），仅在当前回调
 *    执行期间有效；如需长期保留，请由应用层自行拷贝。
 * 2. 回调在 tinycmd_feed_byte() / tinycmd_feed_chunk() 内同步执行；若在中断
 *    上下文喂数据，应避免在回调中执行耗时或阻塞操作（推荐用 RingBuffer 解耦）。
 * 3. 超出 TINYCMD_MAX_ARGS 的多余参数会被静默截断，最后一个保留参数仍保证以
 *    '\0' 结尾。
 *
 * @param user     用户自定义上下文指针（来自 tinycmd_init）
 * @param cmd_name 命令名称（非空 C 字符串）
 * @param argc     解析得到的参数个数（范围 0..TINYCMD_MAX_ARGS）
 * @param argv     参数字符串指针数组
 */
typedef void (*tinycmd_cb_t)(void *user, const char *cmd_name, int argc, char *argv[]);

/**
 * @brief 解析器上下文
 */
typedef struct
{
    void *user;
    uint8_t *buffer;
    uint16_t max_size;
    uint16_t rx_idx;
    bool wait_sync;
    bool is_overflow;
    tinycmd_cb_t callback;
} tinycmd_ctx_t;

/**
 * @brief 初始化解析器上下文
 *
 * @param cmd_ctx  解析器上下文指针（不可为 NULL）
 * @param buf      用户提供的接收缓冲区（不可为 NULL）
 * @param max_size 缓冲区总字节数（至少为 2，其中 1 字节用于末尾 '\0'）
 * @param cb       命令回调指针（允许为 NULL，表示仅解析不回调；也可使用
 *                 tinycmd_dispatch.h 提供的 tinycmd_export_callback /
 *                 tinycmd_table_callback）
 * @param user     透传给回调的用户数据指针（可为 NULL）
 * @return 0 成功，-1 参数非法
 */
int tinycmd_init(tinycmd_ctx_t *cmd_ctx, uint8_t *buf, uint16_t max_size, tinycmd_cb_t cb, void *user);

/**
 * @brief 复位解析器内部状态机（保留缓冲区与回调配置）
 *
 * 调用后解析器立即丢弃未完成帧，重新进入等待 '$' 同步状态。
 *
 * @param cmd_ctx 解析器上下文指针
 */
void tinycmd_reset(tinycmd_ctx_t *cmd_ctx);

/**
 * @brief 按字节注入数据流
 *
 * @param cmd_ctx 解析器上下文指针
 * @param byte    收到的单字节数据
 */
void tinycmd_feed_byte(tinycmd_ctx_t *cmd_ctx, uint8_t byte);

/**
 * @brief 按块注入连续数据流（适用于 DMA、RTOS 队列、USB CDC 等场景）
 *
 * @param cmd_ctx 解析器上下文指针
 * @param data    数据缓冲区指针
 * @param len     数据长度（字节）
 */
void tinycmd_feed_chunk(tinycmd_ctx_t *cmd_ctx, const uint8_t *data, uint16_t len);

#ifdef __cplusplus
}
#endif

#endif /* TINYCMD_H */
