#ifndef TINYCMD_DISPATCH_H
#define TINYCMD_DISPATCH_H

#include "tinycmd.h"

#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief 单条命令注册表项
 */
typedef struct tinycmd_entry
{
    const char *cmd_name; /**< 命令名（非空字符串） */
    tinycmd_cb_t cb;      /**< 命令处理函数 */
    const char *desc;     /**< 命令说明（可用于 HELP 展示，可为 NULL） */
} tinycmd_entry_t;

/**
 * @brief 静态命令表上下文（100% 标准 ISO C99，无任何链接脚本或编译器扩展依赖）
 */
typedef struct
{
    const tinycmd_entry_t *entries; /**< 静态命令表首地址 */
    size_t count;                   /**< 命令表项数 */
    void *user;                     /**< 透传给具体命令回调的用户指针 */
    tinycmd_cb_t on_unknown;        /**< 未匹配到命令时的兜底回调（可为 NULL） */
} tinycmd_table_t;

/**
 * @brief 遍历命令表时的回调函数类型
 */
typedef void (*tinycmd_iter_cb_t)(const tinycmd_entry_t *entry, void *user);

/**
 * @brief 在指定静态命令表中查找并执行命令
 *
 * @param entries  命令表数组
 * @param count    命令表长度
 * @param user     透传给命令回调的用户数据指针
 * @param cmd_name 待查找的命令名
 * @param argc     参数个数
 * @param argv     参数数组
 * @return 0 找到并已执行，-1 未找到或参数无效
 */
int tinycmd_dispatch_table(const tinycmd_entry_t *entries,
                           size_t count,
                           void *user,
                           const char *cmd_name,
                           int argc,
                           char *argv[]);

/**
 * @brief 适配 tinycmd_cb_t 的静态命令表回调
 *
 * 使用方式：将 &my_table 作为 user 传入 tinycmd_init()：
 *   tinycmd_init(&ctx, buf, sizeof(buf), tinycmd_table_callback, &my_table);
 */
void tinycmd_table_callback(void *user, const char *cmd_name, int argc, char *argv[]);

/* =========================================================================
 * 可选：编译期自定义段自动注册引擎（TINYCMD_EXPORT / tinycmd_execute）
 *
 * 如目标编译器不支持自定义段，可定义 -DTINYCMD_ENABLE_EXPORT=0 关闭，
 * 仅使用上方 100% 可移植的静态表接口 tinycmd_dispatch_table()。
 * ========================================================================= */
#ifndef TINYCMD_ENABLE_EXPORT
    #if defined(__GNUC__) || defined(__clang__) || defined(_MSC_VER)
        #define TINYCMD_ENABLE_EXPORT 1
    #else
        #define TINYCMD_ENABLE_EXPORT 0
    #endif
#endif

#if TINYCMD_ENABLE_EXPORT

#if defined(_WIN32)
    #if defined(_MSC_VER)
        #pragma section(".rdata$tinycmd0", read)
        #pragma section(".rdata$tinycmd1", read)
        #pragma section(".rdata$tinycmd2", read)
        #define TINYCMD_EXPORT_PTR_ATTR __declspec(allocate(".rdata$tinycmd1"))
    #elif defined(__GNUC__) || defined(__clang__)
        #define TINYCMD_EXPORT_PTR_ATTR             __attribute__((used, section(".rdata$tinycmd1"), aligned(sizeof(void *))))
    #else
        #error "Unsupported Windows compiler for TINYCMD_ENABLE_EXPORT"
    #endif
#elif defined(__APPLE__)
    #define TINYCMD_EXPORT_PTR_ATTR         __attribute__((used, section("__DATA,__tinycmd"), aligned(sizeof(void *))))
#elif defined(__GNUC__) || defined(__clang__)
    #if defined(TINYCMD_EXPORT_USE_ANCHORS)
        #define TINYCMD_EXPORT_SEC_NAME ".tinycmd_tab.1"
    #else
        #define TINYCMD_EXPORT_SEC_NAME "tinycmd_tab"
    #endif

    #if defined(__has_attribute)
        #if __has_attribute(retain)
            #define TINYCMD_EXPORT_PTR_ATTR                 __attribute__((used, retain, section(TINYCMD_EXPORT_SEC_NAME), aligned(sizeof(void *))))
        #else
            #define TINYCMD_EXPORT_PTR_ATTR                 __attribute__((used, section(TINYCMD_EXPORT_SEC_NAME), aligned(sizeof(void *))))
        #endif
    #else
        #define TINYCMD_EXPORT_PTR_ATTR             __attribute__((used, section(TINYCMD_EXPORT_SEC_NAME), aligned(sizeof(void *))))
    #endif
#else
    #error "Unsupported compiler for TINYCMD_ENABLE_EXPORT; set -DTINYCMD_ENABLE_EXPORT=0"
#endif

/**
 * @brief 注册一条命令（支持自定义命令字符串，例如含 '-' 或 '.' 的命令名）
 *
 * 段中仅存放指向 tinycmd_entry_t 的只读指针（天然按 sizeof(void *) 对齐），
 * 规避 64 位架构结构体段填充错位问题。
 *
 * @param id          本翻译单元内唯一的 C 标识符后缀
 * @param name_str    命令名字符串字面量（如 "LED" 或 "sys.reset"）
 * @param function    回调函数（类型为 tinycmd_cb_t）
 * @param description 命令描述字符串字面量（如 "Control LED: $LED,<0|1>"，可为 NULL）
 */
#define TINYCMD_EXPORT_NAMED(id, name_str, function, description)                                          static const tinycmd_entry_t tinycmd_export_entry_##id = {                                                 (name_str),                                                                                            (function),                                                                                            (description)                                                                                      };                                                                                                     static TINYCMD_EXPORT_PTR_ATTR const tinycmd_entry_t * const tinycmd_export_ptr_##id =                     &tinycmd_export_entry_##id

/**
 * @brief 注册一条命令（命令名与 C 标识符一致）
 *
 * 示例：
 *   TINYCMD_EXPORT(LED, cmd_led, "Control LED: $LED,<0|1>");
 *
 * 注意：
 * - 在嵌入式 ELF 工程中使用 --gc-sections 时，需在链接脚本的只读段中添加：
 *     . = ALIGN(4);
 *     __start_tinycmd_tab = .;
 *     KEEP(*(tinycmd_tab))
 *     __stop_tinycmd_tab = .;
 * - 在桌面 Linux ELF、macOS、Windows（MinGW / MSVC）下无需额外链接脚本。
 */
#define TINYCMD_EXPORT(name, function, description)                                                        TINYCMD_EXPORT_NAMED(name, #name, function, description)

/**
 * @brief 在通过 TINYCMD_EXPORT 注册的命令段中查找并执行命令
 *
 * @return 0 找到并执行成功，-1 未找到命令或参数无效
 */
int tinycmd_execute(void *user, const char *cmd_name, int argc, char *argv[]);

/**
 * @brief 适配 tinycmd_cb_t 的自动注册查表回调（可直接传给 tinycmd_init）
 */
void tinycmd_export_callback(void *user, const char *cmd_name, int argc, char *argv[]);

/**
 * @brief 遍历所有通过 TINYCMD_EXPORT 注册的有效命令（便于实现 $HELP）
 */
void tinycmd_foreach_export(tinycmd_iter_cb_t iter, void *user);

/**
 * @brief 返回已通过 TINYCMD_EXPORT 注册的有效命令数量
 */
size_t tinycmd_export_count(void);

#endif /* TINYCMD_ENABLE_EXPORT */

#ifdef __cplusplus
}
#endif

#endif /* TINYCMD_DISPATCH_H */
