#include "tinycmd.h"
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
    char cmd_name[MAX_CMD_LEN];
    int argc;
    char argv[MAX_CAPTURE_ARGS][MAX_ARG_LEN];
} capture_t;

static capture_t g_cap;

static void reset_capture(void)
{
    memset(&g_cap, 0, sizeof(g_cap));
}

static void test_cb(const char *cmd_name, int argc, char *argv[])
{
    g_cap.called = true;

    if (cmd_name)
    {
        strncpy(g_cap.cmd_name, cmd_name, MAX_CMD_LEN - 1);
        g_cap.cmd_name[MAX_CMD_LEN - 1] = '\0';
    }

    g_cap.argc = (argc > MAX_CAPTURE_ARGS) ? MAX_CAPTURE_ARGS : argc;

    for (int i = 0; i < g_cap.argc; i++)
    {
        if (argv[i])
        {
            strncpy(g_cap.argv[i], argv[i], MAX_ARG_LEN - 1);
            g_cap.argv[i][MAX_ARG_LEN - 1] = '\0';
        }
        else
        {
            g_cap.argv[i][0] = '\0';
        }
    }
}

/* ======================== 辅助喂数据 ======================== */

static void feed_str(tinycmd_ctx_t *p, const char *s)
{
    while (*s)
    {
        tinycmd_feed_byte(p, (uint8_t)*s++);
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
    tinycmd_init(&cmd_ctx, buf, sizeof(buf), test_cb);

    /* 无参数 */
    reset_capture();
    feed_str(&cmd_ctx, "$PING\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "PING") == 0 && g_cap.argc == 0, "无参数命令 $PING\\r");

    /* 单参数 */
    reset_capture();
    feed_str(&cmd_ctx, "$SET,100\n");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "SET") == 0 && g_cap.argc == 1 &&
                    strcmp(g_cap.argv[0], "100") == 0,
                "单参数 $SET,100\\n");

    /* 多参数 */
    reset_capture();
    feed_str(&cmd_ctx, "$MOVE,10,20,30\r\n");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "MOVE") == 0 && g_cap.argc == 3 &&
                    strcmp(g_cap.argv[0], "10") == 0 && strcmp(g_cap.argv[1], "20") == 0 &&
                    strcmp(g_cap.argv[2], "30") == 0,
                "多参数 $MOVE,10,20,30\\r\\n");
}

/* 2. 空参数 / 连续逗号 */
static void test_empty_args(void)
{
    TEST_SECTION("2. 空参数与连续逗号");

    uint8_t buf[128];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, sizeof(buf), test_cb);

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
    TEST_ASSERT(g_cap.called == false, /* 空命令名不回调 */
                "空命令名 + 空参数 $,, 不回调");
}

/* 3. 空命令 / 仅同步字 */
static void test_empty_cmd(void)
{
    TEST_SECTION("3. 空命令与仅同步字");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, sizeof(buf), test_cb);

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
    tinycmd_init(&cmd_ctx, buf, sizeof(buf), test_cb);

    const char *cases[] = {
        "$A\r",
        "$B\n",
        "$C\r\n",
        "$D\n\r",
    };
    const char *expect[] = {"A", "B", "C", "D"};

    for (int i = 0; i < 4; i++)
    {
        reset_capture();
        feed_str(&cmd_ctx, cases[i]);
        TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, expect[i]) == 0 && g_cap.argc == 0, cases[i]);
    }
}

/* 5. 噪声与抢占式同步 */
static void test_noise_and_resync(void)
{
    TEST_SECTION("5. 噪声与抢占式同步");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, sizeof(buf), test_cb);

    /* 噪声后正常帧 */
    reset_capture();
    feed_str(&cmd_ctx, "garbage!!!$OK\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "OK") == 0, "噪声后 $OK");

    /* 半截帧被 $ 抢占 */
    reset_capture();
    feed_str(&cmd_ctx, "$HALF$FULL,1\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "FULL") == 0 && g_cap.argc == 1 &&
                    strcmp(g_cap.argv[0], "1") == 0,
                "半截帧被 $ 抢占 $HALF$FULL,1");

    /* 多个 $ 连续 */
    reset_capture();
    feed_str(&cmd_ctx, "$$$RESET\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "RESET") == 0, "连续 $$$RESET");
}

/* 6. 缓冲区溢出 */
static void test_overflow(void)
{
    TEST_SECTION("6. 缓冲区溢出保护");

    /* 故意使用很小的 buffer */
    uint8_t buf[16]; /* 实际可用 15 字节（留 1 给 \0） */
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, sizeof(buf), test_cb);

    /* 超长命令，应被丢弃，不回调 */
    reset_capture();
    feed_str(&cmd_ctx, "$THIS_IS_A_VERY_LONG_COMMAND_THAT_WILL_OVERFLOW\r");
    TEST_ASSERT(g_cap.called == false, "超长命令溢出后不回调");

    /* 溢出后再来一帧正常帧，应能恢复 */
    reset_capture();
    feed_str(&cmd_ctx, "$RECOVER\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "RECOVER") == 0, "溢出后下一帧能正常恢复");

    /* 刚好填满（max_size-1）应成功 */
    reset_capture();
    /* 15 字节内容 + \0 */
    feed_str(&cmd_ctx, "$ABCDEFGHIJKLM\r"); /* 14 字符 + \0 位置 */
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "ABCDEFGHIJKLM") == 0, "刚好填满可用空间成功解析");
}

/* 7. 参数数量上限 */
static void test_max_args(void)
{
    TEST_SECTION("7. 参数数量上限 TINYCMD_MAX_ARGS");

    uint8_t buf[128];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, sizeof(buf), test_cb);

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
    TEST_ASSERT(g_cap.called && g_cap.argc == TINYCMD_MAX_ARGS, "刚好 TINYCMD_MAX_ARGS 个参数全部收录");

    /* 超过 PROTO_MAX_ARGS，应截断 */
    strcat(frame, ",extra1,extra2"); /* 注意：这里 frame 已经以 \r 结尾，需要重新构造 */
    /* 重新构造超限帧 */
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
    TEST_ASSERT(g_cap.called && g_cap.argc == TINYCMD_MAX_ARGS, "超过 TINYCMD_MAX_ARGS 时静默截断");
}

/* 8. 分块喂入 (feed_chunk) */
static void test_feed_chunk(void)
{
    TEST_SECTION("8. feed_chunk 分块喂入");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, sizeof(buf), test_cb);

    reset_capture();
    /* 故意把一帧拆成多段 */
    feed_chunk_str(&cmd_ctx, "$HEL");
    feed_chunk_str(&cmd_ctx, "LO,12");
    feed_chunk_str(&cmd_ctx, "3\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "HELLO") == 0 && g_cap.argc == 1 &&
                    strcmp(g_cap.argv[0], "123") == 0,
                "跨 chunk 拼帧 $HELLO,123");

    /* 一个 chunk 里多帧 */
    reset_capture();
    feed_chunk_str(&cmd_ctx, "$A\r$B,1\n$C,2,3\r");
    /* 注意：回调会被调用三次，我们只验证最后一次 */
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "C") == 0 && g_cap.argc == 2, "单 chunk 多帧（验证最后一帧）");
}

/* 9. 连续多帧 + 粘包 */
static int g_multi_call_count = 0;

static void multi_cb(const char *cmd, int argc, char *argv[])
{
    (void)argc;
    (void)argv;
    g_multi_call_count++;
    
    /* 检查命令名 */
    if (g_multi_call_count == 1) {
        TEST_ASSERT(strcmp(cmd, "F1") == 0, "第1帧 F1");
    } else if (g_multi_call_count == 2) {
        TEST_ASSERT(strcmp(cmd, "F2") == 0, "第2帧 F2");
    } else if (g_multi_call_count == 3) {
        TEST_ASSERT(strcmp(cmd, "F3") == 0, "第3帧 F3");
    }
}
static void test_multi_frame(void)
{
    TEST_SECTION("9. 连续多帧与粘包");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;

    g_multi_call_count = 0;

    tinycmd_init(&cmd_ctx, buf, sizeof(buf), multi_cb);
    
    feed_str(&cmd_ctx, "$F1\r$F2,x\n$F3,y,z\r");
    
    TEST_ASSERT(g_multi_call_count == 3, "连续三帧全部触发回调");
}

/* 10. 初始化与非法参数 */
static void test_init_and_invalid(void)
{
    TEST_SECTION("10. 初始化与非法参数防护");

    uint8_t buf[32];
    tinycmd_ctx_t cmd_ctx;

    /* 正常初始化 */
    int ret = tinycmd_init(&cmd_ctx, buf, sizeof(buf), test_cb);
    TEST_ASSERT(ret == 0, "正常初始化返回 0");

    /* 空指针 */
    ret = tinycmd_init(NULL, buf, sizeof(buf), test_cb);
    TEST_ASSERT(ret == -1, "cmd_ctx == NULL 返回 -1");

    ret = tinycmd_init(&cmd_ctx, NULL, sizeof(buf), test_cb);
    TEST_ASSERT(ret == -1, "buf == NULL 返回 -1");

    /* buffer 太小 */
    ret = tinycmd_init(&cmd_ctx, buf, 1, test_cb);
    TEST_ASSERT(ret == -1, "max_size < 2 返回 -1");

    /* feed 空指针不应崩溃 */
    tinycmd_feed_byte(NULL, 'A');
    tinycmd_feed_chunk(NULL, (uint8_t *)"ABC", 3);
    tinycmd_feed_chunk(&cmd_ctx, NULL, 5);
    TEST_ASSERT(true, "空指针 feed 不崩溃");
}

/* 11. 特殊字符与边界字符 */
static void test_special_chars(void)
{
    TEST_SECTION("11. 特殊字符处理");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, sizeof(buf), test_cb);

    /* 参数中包含空格、下划线、点等 */
    reset_capture();
    feed_str(&cmd_ctx, "$SET_PARAM,hello_world,3.14,test value\r");
    TEST_ASSERT(g_cap.called && g_cap.argc == 3 && strcmp(g_cap.argv[0], "hello_world") == 0 &&
                    strcmp(g_cap.argv[1], "3.14") == 0 && strcmp(g_cap.argv[2], "test value") == 0,
                "参数含空格/下划线/点");

    /* 注意：协议假设参数中不允许出现 '$'，这里验证会被抢占 */
    reset_capture();
    feed_str(&cmd_ctx, "$CMD,ab$cd\r");
    TEST_ASSERT(g_cap.called && strcmp(g_cap.cmd_name, "cd") == 0, "参数中出现 $ 会触发重新同步（设计行为）");
}

/* 12. 长时间运行压力（简单） */
static void test_stress(void)
{
    TEST_SECTION("12. 简单压力测试（1000 帧）");

    uint8_t buf[64];
    tinycmd_ctx_t cmd_ctx;
    tinycmd_init(&cmd_ctx, buf, sizeof(buf), test_cb);

    int success = 0;
    for (int i = 0; i < 1000; i++)
    {
        char frame[32];
        sprintf(frame, "$T,%d\r", i);
        reset_capture();
        feed_str(&cmd_ctx, frame);
        if (g_cap.called && g_cap.argc == 1)
        {
            int val = atoi(g_cap.argv[0]);
            if (val == i)
                success++;
        }
    }
    TEST_ASSERT(success == 1000, "1000 帧连续解析全部正确");
}

/* ======================== 主入口 ======================== */

int test_tinycmd(void)
{
    printf("=======================================================\n");
    printf("  proto_parser 工业级全面测试套件\n");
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
    test_init_and_invalid();
    test_special_chars();
    test_stress();

    printf("\n=======================================================\n");
    printf("  测试结果汇总\n");
    printf("  总计: %d   通过: %d   失败: %d\n", g_total, g_passed, g_failed);
    printf("=======================================================\n");

    if (g_failed == 0)
    {
        printf("*** ALL TESTS PASSED ***\n");
        return 0;
    }
    else
    {
        printf("*** SOME TESTS FAILED ***\n");
        return 1;
    }
}