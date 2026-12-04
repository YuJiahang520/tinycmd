#include "tinycmd_dispatch.h"

#if TINYCMD_ENABLE_EXPORT

#include <string.h>

/*
 * Cross-translation-unit TINYCMD_EXPORT verification.
 * This command is defined in a separate .c file with no direct call from
 * tests/test_tinycmd.c to prove linker section aggregation works across TUs.
 */

static void cmd_ext_ping(void *user, const char *cmd_name, int argc, char *argv[])
{
    int *counter = (int *)user;
    (void)cmd_name;

    if (counter != NULL)
    {
        *counter += 100;
        if (argc > 0 && strcmp(argv[0], "bonus") == 0)
        {
            *counter += 23;
        }
    }
}

TINYCMD_EXPORT(EXT_PING, cmd_ext_ping, "Cross-TU exported ping, with comma in desc");

#else

/* Keep translation unit non-empty under strict ISO C99 (-Wpedantic) */
typedef int tinycmd_dispatch_extra_unused_t;

#endif /* TINYCMD_ENABLE_EXPORT */
