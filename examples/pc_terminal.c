#include "tinycmd.h"

#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int is_exit_command(const char *line)
{
    return strcmp(line, "quit\n") == 0 ||
           strcmp(line, "quit\r\n") == 0 ||
           strcmp(line, "exit\n") == 0 ||
           strcmp(line, "exit\r\n") == 0 ||
           strcmp(line, "quit") == 0 ||
           strcmp(line, "exit") == 0;
}

static void on_command(const char *cmd_name, int argc, char *argv[])
{
    printf("cmd: %s\n", cmd_name);
    printf("argc: %d\n", argc);

    for (int i = 0; i < argc; i++)
    {
        printf("argv[%d]: %s\n", i, argv[i]);
    }

    putchar('\n');
}

int main(void)
{
    uint8_t parser_buffer[256];
    tinycmd_ctx_t parser;
    char line[256];

    if (tinycmd_init(&parser, parser_buffer, sizeof(parser_buffer), on_command) != 0)
    {
        fprintf(stderr, "tinycmd init failed\n");
        return 1;
    }

    puts("tinycmd PC terminal example");
    puts("Input example: $LED,1");
    puts("Input exit or quit to leave.");
    putchar('\n');

    while (1)
    {
        fputs("> ", stdout);
        fflush(stdout);

        if (fgets(line, sizeof(line), stdin) == NULL)
        {
            break;
        }

        if (is_exit_command(line))
        {
            break;
        }

        tinycmd_feed_chunk(&parser, (const uint8_t *)line, (uint16_t)strlen(line));
    }

    return 0;
}
