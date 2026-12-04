#include "tinycmd.h"
#include "tinycmd_dispatch.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ======================== 测试框架 ======================== */

static int g_total = 0;
static int g_passed = 0;
static int g_failed = 0;

#define TEST_ASSERT(cond, msg)                                                                                         \
    do                                                                                                                 \
    {                                                                                                                  \
        g_total++;                                                                                                     \
        if (cond)                                                                                                      \
        {                                                                                                              \
            g_passed++;                                                                                                \
            printf("  [PASS] %s\n", msg);                                                                              \
        }                                                                                                              \
        else                                                                                                           \
        {                                                                                                              \
            g_failed++;                                                                                                \
            printf("  [FAIL] %s\n", msg);                                                                              \
        }                                                                                                              \
    } while (0)

#define TEST_SECTION(name) printf("\n========== %s ==========\n", name)

/* ======================== 回调结果捕获 ======================== */

#define MAX_CAPTURE_ARGS 16
#define MAX_CMD_LEN      64
#define MAX_ARG_LEN      64

typedef struct
{
    bool called;
    int call_count;
    void *last_user;
    char cmd_name[MAX_CMD_LEN];
    int argc;
    char argv[MAX_CAPTURE_ARGS][MAX_ARG_LEN];
} capture_t;

static capture_t g_cap;

static void reset_capture(void)
{
    memset(&g_cap, 0, sizeof(g_cap));
}

static void capture_into(capture_t *cap, void *user, const char *cmd_name, int argc, char *argv[])
{
    cap->called = true;
    cap->call_count++;
    cap->last_user = user;

    if (cmd_name)
    {
        strncpy(cap->cmd_name, cmd_name, MAX_CMD_LEN - 1);
        cap->cmd_name[MAX_CMD_LEN - 1] = '\0';
    }
    else
    {
        cap->cmd_name[0] = '\0';
    }

    cap->argc = (argc > MAX_CAPTURE_ARGS) ? MAX_CAPTURE_ARGS : argc;

    for (int i = 0; i < cap->argc; i++)
    {
        if (argv[i])
        {
            strncpy(cap->argv[i], argv[i], MAX_ARG_LEN - 1);
            cap->argv[i][MAX_ARG_LEN - 1] = '\0';
        }
        else
        {
            cap->argv[i][0] = '\0';
        }
    }
}

static void test_cb(void *user, const char *cmd_name, int argc, char *argv[])
{
    capture_into(&g_cap, user, cmd_name, argc, argv);
}

/* ======================== 辅助喂数据 ======================== */

static void feed_str(tinycmd_ctx_t *p, const char *s)
{
    while (*s)
    {
        tinycmd_feed_byte(p, (uint8_t)*s++);
    }
}

static void feed_bytes(tinycmd_ctx_t *p, const uint8_t *data, size_t len)
{
    for (size_t i = 0; i < len; i++)
    {
        tinycmd_feed_byte(p, data[i]);
    }
}

static void feed_chunk_str(tinycmd_ctx_t *p, const char *s)
{
    tinycmd_feed_chunk(p, (const uint8_t *)s, (uint16_t)strlen(s));
}

/* ======================== 测试用例 ======================== */

/* 1. 基础正常命令 */
static void test_basic(void)
{
    TEST_SECTION("1. 基础正常命令");

    uint8_t buf[128];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), test_cb, NULL);

    /* 无参数 */
    reset_capture();
    feed_str(&cmd_ctx, "$PING\r");
    TEST_ASSERT(g_cap.called && g_cap.call_count == 1 && strcmp(g_cap.cmd_name, "PING") == 0 && g_cap.argc == 0,
                "无参数命令 $PING\\r");

    /* 单参数 */
    reset_capture();
    feed_str(&cmd_ctx, "$SET,100\n");
    TEST_ASSERT(g_cap.called && g_cap.call_count == 1 && strcmp(g_cap.cmd_name, "SET") == 0 && g_cap.argc == 1 &&
                    strcmp(g_cap.argv[0], "100") == 0,
                "单参数 $SET,100\\n");

    /* 多参数 */
    reset_capture();
    feed_str(&cmd_ctx, "$MOVE,10,20,30\r\n");
    TEST_ASSERT(g_cap.called && g_cap.call_count == 1 && strcmp(g_cap.cmd_name, "MOVE") == 0 && g_cap.argc == 3 &&
                    strcmp(g_cap.argv[0], "10") == 0 && strcmp(g_cap.argv[1], "20") == 0 &&
                    strcmp(g_cap.argv[2], "30") == 0,
                "多参数 $MOVE,10,20,30\\r\\n (仅触发1次)");
}

/* 2. 空参数 / 连续逗号 */
static void test_empty_args(void)
{
    TEST_SECTION("2. 空参数与连续逗号");

    uint8_t buf[128];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), test_cb, NULL);

    /* 末尾空参数 */
    reset_capture();
    feed_str(&cmd_ctx, "$CMD,a,\r");
    TEST_ASSERT(g_cap.called && g_cap.argc == 2 && strcmp(g_cap.argv[0], "a") == 0 && g_cap.argv[1][0] == '\0',
                "末尾空参数 $CMD,a,");

    /* 开头空参数 */
    reset_capture();
    feed_str(&cmd_ctx, "$CMD,,b\r");
    TEST_ASSERT(g_cap.called && g_cap.argc == 2 && g_cap.argv[0][0] == '\0' && strcmp(g_cap.argv[1], "b") == 0,
                "开头空参数 $CMD,,b");

    /* 中间连续空参数 */
    reset_capture();
    feed_str(&cmd_ctx, "$CMD,a,,b\r");
    TEST_ASSERT(g_cap.called && g_cap.argc == 3 && strcmp(g_cap.argv[0], "a") == 0 && g_cap.argv[1][0] == '\0' &&
                    strcmp(g_cap.argv[2], "b") == 0,
                "中间空参数 $CMD,a,,b");

    /* 只有逗号 */
    reset_capture();
    feed_str(&cmd_ctx, "$,,\r");
    TEST_ASSERT(g_cap.called == false, "空命令名 + 空参数 $,, 不回调");
}

/* 3. 空命令 / 仅同步字 */
static void test_empty_cmd(void)
{
    TEST_SECTION("3. 空命令与仅同步字");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), test_cb, NULL);

    reset_capture();
    feed_str(&cmd_ctx, "$\r");
    TEST_ASSERT(g_cap.called == false, "仅 $\\r 不回调");

    reset_capture();
    feed_str(&cmd_ctx, "$\n");
    TEST_ASSERT(g_cap.called == false, "仅 $\\n 不回调");

    reset_capture();
    feed_str(&cmd_ctx, "$,\r");
    TEST_ASSERT(g_cap.called == false, "$,\\r 空命令名不回调");
}

/* 4. 结束符组合 */
static void test_terminators(void)
{
    TEST_SECTION("4. 各种结束符组合");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), test_cb, NULL);

    const char *cases[] = {"$A\r", "$B\n", "$C\r\n", "$D\n\r"};
    const char *labels[] = {"$A\\r", "$B\\n", "$C\\r\\n (单次回调)", "$D\\n\\r (单次回调)"};
    const char *expect[] = {"A", "B", "C", "D"};

    for (int i = 0; i < 4; i++)
    {
        reset_capture();
        feed_str(&cmd_ctx, cases[i]);
        TEST_ASSERT(g_cap.called && g_cap.call_count == 1 && strcmp(g_cap.cmd_name, expect[i]) == 0 &&
                        g_cap.argc == 0,
                    labels[i]);
    }
}

/* 5. 噪声、抢占式同步与手动复位 */
static void test_noise_and_resync(void)
{
    TEST_SECTION("5. 噪声、抢占式同步与复位");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), test_cb, NULL);

    /* 噪声后正常帧 */
    reset_capture();
    feed_str(&cmd_ctx, "garbage!!!$OK\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "OK") == 0, "噪声后 $OK");

    /* 半截帧被 $ 抢占 */
    reset_capture();
    feed_str(&cmd_ctx, "$HALF$FULL,1\r");
    TEST_ASSERT(g_cap.called && g_cap.call_count == 1 && strcmp(g_cap.cmd_name, "FULL") == 0 && g_cap.argc == 1 &&
                    strcmp(g_cap.argv[0], "1") == 0,
                "半截帧被 $ 抢占 $HALF$FULL,1");

    /* 多个 $ 连续 */
    reset_capture();
    feed_str(&cmd_ctx, "$$$RESET\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "RESET") == 0, "连续 $$$RESET");

    /* tinycmd_reset 主动丢弃半截帧 */
    reset_capture();
    feed_str(&cmd_ctx, "$ABORT_ME");
    tinycmd_reset(&cmd_ctx);
    feed_str(&cmd_ctx, "\r$AFTER_RESET\r");
    TEST_ASSERT(g_cap.called && g_cap.call_count == 1 && strcmp(g_cap.cmd_name, "AFTER_RESET") == 0,
                "tinycmd_reset 丢弃半包并正常接收下一帧");
}

/* 6. 缓冲区溢出保护与精确边界 */
static void test_overflow(void)
{
    TEST_SECTION("6. 缓冲区溢出保护与精确边界");

    uint8_t buf[16]; /* 可用负载 15 字节 + 1 字节 '\0' */
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), test_cb, NULL);

    /* 超长命令，应被丢弃，不回调 */
    reset_capture();
    feed_str(&cmd_ctx, "$THIS_IS_A_VERY_LONG_COMMAND_THAT_WILL_OVERFLOW\r");
    TEST_ASSERT(g_cap.called == false, "超长命令溢出后不回调");

    /* 溢出后再来一帧正常帧，应能恢复 */
    reset_capture();
    feed_str(&cmd_ctx, "$RECOVER\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "RECOVER") == 0, "溢出后下一帧能正常恢复");

    /* 溢出中途直接被 '$' 抢占（无 \r\n），应立即恢复 */
    reset_capture();
    feed_str(&cmd_ctx, "$OVERFLOW_WITHOUT_NEWLINE_123456$PREEMPT,9\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "PREEMPT") == 0 && g_cap.argc == 1 &&
                    strcmp(g_cap.argv[0], "9") == 0,
                "溢出中途被 $ 直接抢占恢复");

    /* 精确满载边界：15 字节 (max_size - 1) 必须成功 */
    reset_capture();
    feed_str(&cmd_ctx, "$ABCDEFGHIJKLMNO\r"); /* 15 字节 */
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "ABCDEFGHIJKLMNO") == 0,
                "精确满载边界 max_size-1 (15字节) 成功解析");

    /* 精确溢出边界：16 字节 (max_size) 必须丢弃 */
    reset_capture();
    feed_str(&cmd_ctx, "$ABCDEFGHIJKLMNOP\r"); /* 16 字节 */
    TEST_ASSERT(g_cap.called == false, "精确溢出边界 max_size (16字节) 被丢弃");

    /* 最小缓冲区 max_size == 2 边界测试 */
    uint8_t tiny_buf[2];
    tinycmd_ctx_t tiny_ctx;
    TEST_ASSERT(tinycmd_init(&tiny_ctx, tiny_buf, (uint16_t)sizeof(tiny_buf), test_cb, NULL) == 0,
                "max_size == 2 初始化成功");

    reset_capture();
    feed_str(&tiny_ctx, "$X\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "X") == 0, "max_size == 2 时单字符命令 $X\\r 成功");

    reset_capture();
    feed_str(&tiny_ctx, "$XY\r");
    TEST_ASSERT(g_cap.called == false, "max_size == 2 时双字符命令 $XY\\r 溢出丢弃");
}

/* 7. 参数数量上限 */
static void test_max_args(void)
{
    TEST_SECTION("7. 参数数量上限 TINYCMD_MAX_ARGS");

    uint8_t buf[128];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), test_cb, NULL);

    /* 构造刚好 TINYCMD_MAX_ARGS 个参数 */
    char frame[256];
    strcpy(frame, "$CMD");
    for (int i = 0; i < TINYCMD_MAX_ARGS; i++)
    {
        char tmp[16];
        sprintf(tmp, ",%d", i);
        strcat(frame, tmp);
    }
    strcat(frame, "\r");

    reset_capture();
    feed_str(&cmd_ctx, frame);
    bool exact_ok = g_cap.called && g_cap.argc == TINYCMD_MAX_ARGS;
    for (int i = 0; i < TINYCMD_MAX_ARGS && exact_ok; i++)
    {
        char expect[16];
        sprintf(expect, "%d", i);
        if (strcmp(g_cap.argv[i], expect) != 0)
        {
            exact_ok = false;
        }
    }
    TEST_ASSERT(exact_ok, "刚好 TINYCMD_MAX_ARGS 个参数全部准确收录");

    /* 超过 TINYCMD_MAX_ARGS，静默截断且末尾保留参数独立封口 */
    strcpy(frame, "$CMD");
    for (int i = 0; i < TINYCMD_MAX_ARGS + 3; i++)
    {
        char tmp[16];
        sprintf(tmp, ",%d", i);
        strcat(frame, tmp);
    }
    strcat(frame, "\r");

    reset_capture();
    feed_str(&cmd_ctx, frame);
    char last_expect[16];
    sprintf(last_expect, "%d", TINYCMD_MAX_ARGS - 1);
    TEST_ASSERT(g_cap.called && g_cap.argc == TINYCMD_MAX_ARGS &&
                    strcmp(g_cap.argv[TINYCMD_MAX_ARGS - 1], last_expect) == 0,
                "超过 TINYCMD_MAX_ARGS 时静默截断且末参数正确封口");
}

/* 8. 分块喂入 (feed_chunk) */
typedef struct
{
    int count;
    char names[4][16];
    int argcs[4];
} chunk_history_t;

static void chunk_hist_cb(void *user, const char *cmd_name, int argc, char *argv[])
{
    chunk_history_t *h = (chunk_history_t *)user;
    (void)argv;

    if (h->count < 4)
    {
        strncpy(h->names[h->count], cmd_name, sizeof(h->names[0]) - 1);
        h->names[h->count][sizeof(h->names[0]) - 1] = '\0';
        h->argcs[h->count] = argc;
    }
    h->count++;
}

static void test_feed_chunk(void)
{
    TEST_SECTION("8. feed_chunk 分块喂入");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), test_cb, NULL);

    reset_capture();
    feed_chunk_str(&cmd_ctx, "$HEL");
    tinycmd_feed_chunk(&cmd_ctx, (const uint8_t *)"IGNORED", 0u);
    feed_chunk_str(&cmd_ctx, "LO,12");
    feed_chunk_str(&cmd_ctx, "3\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "HELLO") == 0 && g_cap.argc == 1 &&
                    strcmp(g_cap.argv[0], "123") == 0,
                "跨 chunk 拼帧（含 len==0 空块）$HELLO,123");

    /* 单 chunk 多帧：逐帧全部校验 */
    chunk_history_t hist;
    memset(&hist, 0, sizeof(hist));
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), chunk_hist_cb, &hist);
    feed_chunk_str(&cmd_ctx, "$A\r$B,1\n$C,2,3\r");
    TEST_ASSERT(hist.count == 3 && strcmp(hist.names[0], "A") == 0 && hist.argcs[0] == 0 &&
                    strcmp(hist.names[1], "B") == 0 && hist.argcs[1] == 1 && strcmp(hist.names[2], "C") == 0 &&
                    hist.argcs[2] == 2,
                "单 chunk 多帧逐帧验证 ($A, $B, $C)");
}

/* 9. 连续多帧 + 粘包 */
static int g_multi_call_count = 0;

static void multi_cb(void *user, const char *cmd, int argc, char *argv[])
{
    (void)user;
    g_multi_call_count++;

    if (g_multi_call_count == 1)
    {
        TEST_ASSERT(strcmp(cmd, "F1") == 0 && argc == 0, "第1帧 F1");
    }
    else if (g_multi_call_count == 2)
    {
        TEST_ASSERT(strcmp(cmd, "F2") == 0 && argc == 1 && strcmp(argv[0], "x") == 0, "第2帧 F2,x");
    }
    else if (g_multi_call_count == 3)
    {
        TEST_ASSERT(strcmp(cmd, "F3") == 0 && argc == 2 && strcmp(argv[0], "y") == 0 && strcmp(argv[1], "z") == 0,
                    "第3帧 F3,y,z");
    }
}

static void test_multi_frame(void)
{
    TEST_SECTION("9. 连续多帧与粘包");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;

    g_multi_call_count = 0;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), multi_cb, NULL);
    feed_str(&cmd_ctx, "$F1\r$F2,x\n$F3,y,z\r");

    TEST_ASSERT(g_multi_call_count == 3, "连续三帧全部触发回调");
}

/* 10. 初始化防护与多实例 user 透传 */
static void dual_ctx_cb(void *user, const char *cmd_name, int argc, char *argv[])
{
    capture_t *cap = (capture_t *)user;
    capture_into(cap, user, cmd_name, argc, argv);
}

static void test_init_and_user_context(void)
{
    TEST_SECTION("10. 初始化防护与多上下文 user 透传");

    uint8_t buf[32];
    tinycmd_ctx_t cmd_ctx;

    TEST_ASSERT(tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), test_cb, NULL) == 0, "正常初始化返回 0");
    TEST_ASSERT(tinycmd_init(NULL, buf, (uint16_t)sizeof(buf), test_cb, NULL) == -1, "cmd_ctx == NULL 返回 -1");
    TEST_ASSERT(tinycmd_init(&cmd_ctx, NULL, (uint16_t)sizeof(buf), test_cb, NULL) == -1, "buf == NULL 返回 -1");
    TEST_ASSERT(tinycmd_init(&cmd_ctx, buf, 0u, test_cb, NULL) == -1, "max_size == 0 返回 -1");
    TEST_ASSERT(tinycmd_init(&cmd_ctx, buf, 1u, test_cb, NULL) == -1, "max_size == 1 返回 -1");

    /* cb == NULL 应安全解析不崩溃 */
    TEST_ASSERT(tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), NULL, NULL) == 0, "cb == NULL 允许初始化");
    feed_str(&cmd_ctx, "$NOCB,1,2\r");

    /* 空指针 feed / reset 不崩溃 */
    tinycmd_reset(NULL);
    tinycmd_feed_byte(NULL, (uint8_t)'A');
    tinycmd_feed_chunk(NULL, (const uint8_t *)"ABC", 3u);
    tinycmd_feed_chunk(&cmd_ctx, NULL, 5u);
    TEST_ASSERT(true, "空指针与空回调调用均安全无崩溃");

    /* 双实例交替半包输入，通过 user 指针精确隔离 */
    uint8_t buf_a[64];
    uint8_t buf_b[64];
    tinycmd_ctx_t ctx_a;
    tinycmd_ctx_t ctx_b;
    capture_t cap_a;
    capture_t cap_b;
    memset(&cap_a, 0, sizeof(cap_a));
    memset(&cap_b, 0, sizeof(cap_b));

    tinycmd_init(&ctx_a, buf_a, (uint16_t)sizeof(buf_a), dual_ctx_cb, &cap_a);
    tinycmd_init(&ctx_b, buf_b, (uint16_t)sizeof(buf_b), dual_ctx_cb, &cap_b);

    feed_str(&ctx_a, "$UART1,");
    feed_str(&ctx_b, "$UART2,val");
    feed_str(&ctx_a, "111\r");
    feed_str(&ctx_b, "_b\n");

    TEST_ASSERT(cap_a.called && cap_a.last_user == &cap_a && strcmp(cap_a.cmd_name, "UART1") == 0 &&
                    strcmp(cap_a.argv[0], "111") == 0 && cap_b.called && cap_b.last_user == &cap_b &&
                    strcmp(cap_b.cmd_name, "UART2") == 0 && strcmp(cap_b.argv[0], "val_b") == 0,
                "双上下文交替半包解析且 user 指针透传互不干扰");
}

/* 11. 特殊字符与内嵌 NUL (0x00) 防护 */
static void test_special_chars_and_nul(void)
{
    TEST_SECTION("11. 特殊字符与内嵌 NUL (0x00) 防护");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), test_cb, NULL);

    /* 参数中包含空格、下划线、点等 */
    reset_capture();
    feed_str(&cmd_ctx, "$SET_PARAM,hello_world,3.14,test value\r");
    TEST_ASSERT(g_cap.called && g_cap.argc == 3 && strcmp(g_cap.argv[0], "hello_world") == 0 &&
                    strcmp(g_cap.argv[1], "3.14") == 0 && strcmp(g_cap.argv[2], "test value") == 0,
                "参数含空格/下划线/点");

    /* 参数中出现 $ 触发重新同步 */
    reset_capture();
    feed_str(&cmd_ctx, "$CMD,ab$cd\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "cd") == 0, "参数中出现 $ 触发重新同步（设计行为）");

    /* 帧中夹杂 0x00 应作为损坏帧拒收，防止静默截断 */
    const uint8_t nul_mid[] = {'$', 'L', 'E', 'D', 0x00, ',', '1', '\r'};
    reset_capture();
    feed_bytes(&cmd_ctx, nul_mid, sizeof(nul_mid));
    TEST_ASSERT(g_cap.called == false, "帧中夹杂 0x00 被拒收（不静默截断）");

    /* 0x00 后紧跟新 '$' 立即恢复 */
    const uint8_t nul_recover[] = {'$', 'B', 'A', 'D', 0x00, '$', 'G', 'O', 'O', 'D', '\r'};
    reset_capture();
    feed_bytes(&cmd_ctx, nul_recover, sizeof(nul_recover));
    TEST_ASSERT(g_cap.called && g_cap.call_count == 1 && strcmp(g_cap.cmd_name, "GOOD") == 0,
                "0x00 异常帧后遇到 $ 立即恢复");
}

/* 12. 静态命令表分发测试 (tinycmd_dispatch_table / tinycmd_table_callback) */
typedef struct
{
    int sum;
    int unknown_count;
    char last_unknown[32];
} dispatch_state_t;

static void tbl_add_cb(void *user, const char *cmd_name, int argc, char *argv[])
{
    dispatch_state_t *st = (dispatch_state_t *)user;
    (void)cmd_name;
    if (argc >= 2)
    {
        st->sum = atoi(argv[0]) + atoi(argv[1]);
    }
}

static void tbl_unknown_cb(void *user, const char *cmd_name, int argc, char *argv[])
{
    dispatch_state_t *st = (dispatch_state_t *)user;
    (void)argc;
    (void)argv;
    st->unknown_count++;
    strncpy(st->last_unknown, cmd_name, sizeof(st->last_unknown) - 1);
    st->last_unknown[sizeof(st->last_unknown) - 1] = '\0';
}

static void test_table_dispatch(void)
{
    TEST_SECTION("12. 静态命令表分发 (tinycmd_table_callback)");

    static const tinycmd_entry_t s_table_entries[] = {
        {"ADD", tbl_add_cb, "Add two integers"},
        {NULL, NULL, "Null guard entry"},
    };

    dispatch_state_t st;
    memset(&st, 0, sizeof(st));

    tinycmd_table_t table = {
        s_table_entries,
        sizeof(s_table_entries) / sizeof(s_table_entries[0]),
        &st,
        tbl_unknown_cb,
    };

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), tinycmd_table_callback, &table);

    feed_str(&cmd_ctx, "$ADD,17,25\r");
    TEST_ASSERT(st.sum == 42 && st.unknown_count == 0, "静态表匹配 $ADD,17,25 并计算 42");

    feed_str(&cmd_ctx, "$NO_SUCH_CMD,1\r");
    TEST_ASSERT(st.unknown_count == 1 && strcmp(st.last_unknown, "NO_SUCH_CMD") == 0,
                "静态表未命中时触发 on_unknown 兜底回调");

    TEST_ASSERT(tinycmd_dispatch_table(s_table_entries, 2u, &st, "MISSING", 0, NULL) == -1,
                "tinycmd_dispatch_table 未命中返回 -1");
}

/* 13. 编译期段自动注册查表测试 (TINYCMD_EXPORT / tinycmd_execute) */
#if TINYCMD_ENABLE_EXPORT

static void exp_mul_cb(void *user, const char *cmd_name, int argc, char *argv[])
{
    int *out = (int *)user;
    (void)cmd_name;
    if (out != NULL && argc >= 2)
    {
        *out = atoi(argv[0]) * atoi(argv[1]);
    }
}

static void exp_sys_ver_cb(void *user, const char *cmd_name, int argc, char *argv[])
{
    int *out = (int *)user;
    (void)cmd_name;
    (void)argc;
    (void)argv;
    if (out != NULL)
    {
        *out = 2026;
    }
}

TINYCMD_EXPORT(MUL, exp_mul_cb, "Multiply two ints: $MUL,a,b");
TINYCMD_EXPORT_NAMED(sys_ver, "sys.ver", exp_sys_ver_cb, "Query firmware version");

typedef struct
{
    size_t count;
    bool found_mul;
    bool found_sys_ver;
    bool found_ext_ping;
    bool desc_clean;
} iter_check_t;

static void check_export_iter(const tinycmd_entry_t *entry, void *user)
{
    iter_check_t *chk = (iter_check_t *)user;
    chk->count++;

    if (strcmp(entry->cmd_name, "MUL") == 0)
    {
        chk->found_mul = true;
        if (entry->desc && strcmp(entry->desc, "Multiply two ints: $MUL,a,b") == 0)
        {
            chk->desc_clean = true;
        }
    }
    else if (strcmp(entry->cmd_name, "sys.ver") == 0)
    {
        chk->found_sys_ver = true;
    }
    else if (strcmp(entry->cmd_name, "EXT_PING") == 0)
    {
        chk->found_ext_ping = true;
    }
}

static void test_export_dispatch(void)
{
    TEST_SECTION("13. 编译期段自动注册引擎 (TINYCMD_EXPORT)");

    iter_check_t chk;
    memset(&chk, 0, sizeof(chk));
    tinycmd_foreach_export(check_export_iter, &chk);

    TEST_ASSERT(tinycmd_export_count() == chk.count && chk.count >= 3u, "导出命令计数与遍历数量一致 (>=3)");
    TEST_ASSERT(chk.found_mul && chk.found_sys_ver && chk.found_ext_ping,
                "同 TU + 非标识符名 (sys.ver) + 跨 TU (EXT_PING) 全部注册成功");
    TEST_ASSERT(chk.desc_clean, "TINYCMD_EXPORT 描述字符串无多余引号且支持逗号");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    int result = 0;

    /* 直接将类型完全匹配的 tinycmd_export_callback 传入 tinycmd_init */
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), tinycmd_export_callback, &result);

    feed_str(&cmd_ctx, "$MUL,6,7\r");
    TEST_ASSERT(result == 42, "tinycmd_export_callback 执行 $MUL,6,7 == 42");

    result = 0;
    feed_str(&cmd_ctx, "$sys.ver\r");
    TEST_ASSERT(result == 2026, "TINYCMD_EXPORT_NAMED 执行 $sys.ver == 2026");

    result = 0;
    feed_str(&cmd_ctx, "$EXT_PING,bonus\r");
    TEST_ASSERT(result == 123, "跨翻译单元导出命令 $EXT_PING,bonus == 123");

    TEST_ASSERT(tinycmd_execute(&result, "UNKNOWN_CMD", 0, NULL) == -1, "tinycmd_execute 未命中返回 -1");
}

#endif /* TINYCMD_ENABLE_EXPORT */

/* 14. 压力测试 + 确定性模糊测试 */
static uint32_t lcg_next(uint32_t *state)
{
    *state = (*state * 1664525u) + 1013904223u;
    return *state;
}

static void test_fuzz_and_stress(void)
{
    TEST_SECTION("14. 压力测试与确定性模糊测试");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, (uint16_t)sizeof(buf), test_cb, NULL);

    /* 1000 帧连续解析 */
    int success = 0;
    for (int i = 0; i < 1000; i++)
    {
        char frame[32];
        sprintf(frame, "$T,%d\r", i);
        reset_capture();
        feed_str(&cmd_ctx, frame);
        if (g_cap.called && g_cap.argc == 1 && atoi(g_cap.argv[0]) == i)
        {
            success++;
        }
    }
    TEST_ASSERT(success == 1000, "1000 帧连续解析全部正确");

    /* 确定性 Fuzz：20,000 字节含特殊控制字节的随机分块流 */
    uint8_t small_buf[24];
    tinycmd_ctx_t fuzz_ctx;
    tinycmd_init(&fuzz_ctx, small_buf, (uint16_t)sizeof(small_buf), test_cb, NULL);

    uint32_t rng = 0x12345678u;
    uint8_t chunk[37];
    const uint8_t specials[] = {'$', ',', '\r', '\n', 0x00, 'A', '1', 0xFF};

    size_t fed = 0u;
    while (fed < 20000u)
    {
        uint16_t n = (uint16_t)((lcg_next(&rng) % (uint32_t)sizeof(chunk)) + 1u);
        for (uint16_t i = 0u; i < n; i++)
        {
            uint32_t r = lcg_next(&rng);
            if ((r & 3u) == 0u)
            {
                chunk[i] = specials[(r >> 8) % (uint32_t)sizeof(specials)];
            }
            else
            {
                chunk[i] = (uint8_t)(r & 0xFFu);
            }
        }
        tinycmd_feed_chunk(&fuzz_ctx, chunk, n);
        fed += n;
    }

    /* Fuzz 结束后立即注入正常帧，验证状态机 100% 恢复 */
    reset_capture();
    feed_str(&fuzz_ctx, "$FUZZ_OK,42\r");
    TEST_ASSERT(g_cap.called && g_cap.call_count == 1 && strcmp(g_cap.cmd_name, "FUZZ_OK") == 0 &&
                    g_cap.argc == 1 && strcmp(g_cap.argv[0], "42") == 0,
                "20,000 字节确定性 Fuzz 后无崩溃且状态机立即恢复");
}

/* ======================== 主入口 ======================== */

int test_tinycmd(void)
{
    printf("=======================================================\n");
    printf("  tinycmd 全面单元测试套件\n");
    printf("=======================================================\n");

    test_basic();
    test_empty_args();
    test_empty_cmd();
    test_terminators();
    test_noise_and_resync();
    test_overflow();
    test_max_args();
    test_feed_chunk();
    test_multi_frame();
    test_init_and_user_context();
    test_special_chars_and_nul();
    test_table_dispatch();
#if TINYCMD_ENABLE_EXPORT
    test_export_dispatch();
#endif
    test_fuzz_and_stress();

    printf("\n=======================================================\n");
    printf("  测试结果汇总\n");
    printf("  总计: %d   通过: %d   失败: %d\n", g_total, g_passed, g_failed);
    printf("=======================================================\n");

    if (g_failed == 0)
    {
        printf("*** ALL TESTS PASSED ***\n");
        return 0;
    }

    printf("*** SOME TESTS FAILED ***\n");
    return 1;
}
