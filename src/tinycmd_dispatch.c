#include "tinycmd_dispatch.h"

#include <stdbool.h>
#include <stdint.h>

/**
 * @brief 零 libc 依赖的字符串相等比较
 */
static bool tinycmd_str_equal(const char *a, const char *b)
{
    if (!a || !b)
    {
        return false;
    }

    while (*a != '\0' && *b != '\0')
    {
        if (*a != *b)
        {
            return false;
        }
        a++;
        b++;
    }

    return (*a == '\0' && *b == '\0');
}

int tinycmd_dispatch_table(const tinycmd_entry_t *entries,
                           size_t count,
                           void *user,
                           const char *cmd_name,
                           int argc,
                           char *argv[])
{
    if (!entries || count == 0u || !cmd_name || cmd_name[0] == '\0')
    {
        return -1;
    }

    for (size_t i = 0u; i < count; i++)
    {
        const tinycmd_entry_t *entry = &entries[i];

        if (!entry->cmd_name || !entry->cb)
        {
            continue;
        }

        if (tinycmd_str_equal(entry->cmd_name, cmd_name))
        {
            entry->cb(user, cmd_name, argc, argv);
            return 0;
        }
    }

    return -1;
}

void tinycmd_table_callback(void *user, const char *cmd_name, int argc, char *argv[])
{
    const tinycmd_table_t *table = (const tinycmd_table_t *)user;

    if (!table)
    {
        return;
    }

    if (tinycmd_dispatch_table(table->entries, table->count, table->user, cmd_name, argc, argv) != 0)
    {
        if (table->on_unknown != NULL)
        {
            table->on_unknown(table->user, cmd_name, argc, argv);
        }
    }
}

#if TINYCMD_ENABLE_EXPORT

#if defined(_WIN32)

#if defined(_MSC_VER)
static __declspec(allocate(".rdata$tinycmd0")) const tinycmd_entry_t * const tinycmd_export_start_anchor = NULL;
static __declspec(allocate(".rdata$tinycmd2")) const tinycmd_entry_t * const tinycmd_export_end_anchor = NULL;
#else
static __attribute__((used, section(".rdata$tinycmd0"), aligned(sizeof(void *))))
const tinycmd_entry_t * const tinycmd_export_start_anchor = NULL;
static __attribute__((used, section(".rdata$tinycmd2"), aligned(sizeof(void *))))
const tinycmd_entry_t * const tinycmd_export_end_anchor = NULL;
#endif

static void tinycmd_get_export_bounds(uintptr_t *begin_addr, uintptr_t *end_addr)
{
    volatile uintptr_t start = (uintptr_t)&tinycmd_export_start_anchor + sizeof(tinycmd_export_start_anchor);
    volatile uintptr_t stop = (uintptr_t)&tinycmd_export_end_anchor;
    *begin_addr = start;
    *end_addr = stop;
}

#elif defined(__APPLE__)

extern const tinycmd_entry_t * const tinycmd_macho_start[] __asm("section$start$__DATA$__tinycmd");
extern const tinycmd_entry_t * const tinycmd_macho_end[] __asm("section$end$__DATA$__tinycmd");

static __attribute__((used, section("__DATA,__tinycmd"), aligned(sizeof(void *))))
const tinycmd_entry_t * const tinycmd_macho_sentinel = NULL;

static void tinycmd_get_export_bounds(uintptr_t *begin_addr, uintptr_t *end_addr)
{
    volatile uintptr_t start = (uintptr_t)tinycmd_macho_start;
    volatile uintptr_t stop = (uintptr_t)tinycmd_macho_end;
    *begin_addr = start;
    *end_addr = stop;
}

#elif defined(TINYCMD_EXPORT_USE_ANCHORS)

static __attribute__((used, section(".tinycmd_tab.0"), aligned(sizeof(void *))))
const tinycmd_entry_t * const tinycmd_export_start_anchor = NULL;
static __attribute__((used, section(".tinycmd_tab.2"), aligned(sizeof(void *))))
const tinycmd_entry_t * const tinycmd_export_end_anchor = NULL;

static void tinycmd_get_export_bounds(uintptr_t *begin_addr, uintptr_t *end_addr)
{
    volatile uintptr_t start = (uintptr_t)&tinycmd_export_start_anchor + sizeof(tinycmd_export_start_anchor);
    volatile uintptr_t stop = (uintptr_t)&tinycmd_export_end_anchor;
    *begin_addr = start;
    *end_addr = stop;
}

#elif defined(__ARMCC_VERSION) && (__ARMCC_VERSION >= 6010050)

extern const tinycmd_entry_t * const Image$$tinycmd_tab$$Base[];
extern const tinycmd_entry_t * const Image$$tinycmd_tab$$Limit[];

static TINYCMD_EXPORT_PTR_ATTR const tinycmd_entry_t * const tinycmd_armcc_sentinel = NULL;

static void tinycmd_get_export_bounds(uintptr_t *begin_addr, uintptr_t *end_addr)
{
    volatile uintptr_t start = (uintptr_t)Image$$tinycmd_tab$$Base;
    volatile uintptr_t stop = (uintptr_t)Image$$tinycmd_tab$$Limit;
    *begin_addr = start;
    *end_addr = stop;
}

#else /* Standard ELF (GNU ld / lld / arm-none-eabi-gcc / riscv-none-elf-gcc) */

extern const tinycmd_entry_t * const __start_tinycmd_tab[];
extern const tinycmd_entry_t * const __stop_tinycmd_tab[];

/* 保证即使工程内尚未导出任何命令，tinycmd_tab 段依然存在而不报未定义符号 */
static TINYCMD_EXPORT_PTR_ATTR const tinycmd_entry_t * const tinycmd_elf_sentinel = NULL;

static void tinycmd_get_export_bounds(uintptr_t *begin_addr, uintptr_t *end_addr)
{
    volatile uintptr_t start = (uintptr_t)__start_tinycmd_tab;
    volatile uintptr_t stop = (uintptr_t)__stop_tinycmd_tab;
    *begin_addr = start;
    *end_addr = stop;
}

#endif

int tinycmd_execute(void *user, const char *cmd_name, int argc, char *argv[])
{
    uintptr_t cur = 0u;
    uintptr_t end = 0u;

    if (!cmd_name || cmd_name[0] == '\0')
    {
        return -1;
    }

    tinycmd_get_export_bounds(&cur, &end);

    while (cur + sizeof(const tinycmd_entry_t *) <= end)
    {
        const tinycmd_entry_t *entry = *(const tinycmd_entry_t * const *)cur;
        cur += sizeof(const tinycmd_entry_t *);

        if (!entry || !entry->cmd_name || !entry->cb)
        {
            continue;
        }

        if (tinycmd_str_equal(entry->cmd_name, cmd_name))
        {
            entry->cb(user, cmd_name, argc, argv);
            return 0;
        }
    }

    return -1;
}

void tinycmd_export_callback(void *user, const char *cmd_name, int argc, char *argv[])
{
    (void)tinycmd_execute(user, cmd_name, argc, argv);
}

void tinycmd_foreach_export(tinycmd_iter_cb_t iter, void *user)
{
    uintptr_t cur = 0u;
    uintptr_t end = 0u;

    if (!iter)
    {
        return;
    }

    tinycmd_get_export_bounds(&cur, &end);

    while (cur + sizeof(const tinycmd_entry_t *) <= end)
    {
        const tinycmd_entry_t *entry = *(const tinycmd_entry_t * const *)cur;
        cur += sizeof(const tinycmd_entry_t *);

        if (!entry || !entry->cmd_name || !entry->cb)
        {
            continue;
        }

        iter(entry, user);
    }
}

size_t tinycmd_export_count(void)
{
    uintptr_t cur = 0u;
    uintptr_t end = 0u;
    size_t count = 0u;

    tinycmd_get_export_bounds(&cur, &end);

    while (cur + sizeof(const tinycmd_entry_t *) <= end)
    {
        const tinycmd_entry_t *entry = *(const tinycmd_entry_t * const *)cur;
        cur += sizeof(const tinycmd_entry_t *);

        if (entry && entry->cmd_name && entry->cb)
        {
            count++;
        }
    }

    return count;
}

#endif /* TINYCMD_ENABLE_EXPORT */
