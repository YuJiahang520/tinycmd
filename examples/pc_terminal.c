#include "tinycmd.h"
#include "tinycmd_dispatch.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

typedef struct
{
    bool led_on;
    uint32_t cmd_count;
} demo_app_t;

static int is_exit_command(const char *line)
{
    return strcmp(line, "quit\n") == 0 ||
           strcmp(line, "quit\r\n") == 0 ||
           strcmp(line, "exit\n") == 0 ||
           strcmp(line, "exit\r\n") == 0 ||
           strcmp(line, "quit") == 0 ||
           strcmp(line, "exit") == 0;
}

static void print_help_entry(const tinycmd_entry_t *entry, void *user)
{
    (void)user;
    printf("  %-10s %s\n", entry->cmd_name, entry->desc ? entry->desc : "");
}

static void cmd_help(void *user, const char *cmd_name, int argc, char *argv[])
{
    (void)user;
    (void)cmd_name;
    (void)argc;
    (void)argv;

    puts("Registered commands:");
    tinycmd_foreach_export(print_help_entry, NULL);
}

static void cmd_ping(void *user, const char *cmd_name, int argc, char *argv[])
{
    demo_app_t *app = (demo_app_t *)user;
    (void)cmd_name;
    (void)argc;
    (void)argv;

    printf("PONG (commands handled: %u)\n", (unsigned)app->cmd_count);
}

static void cmd_led(void *user, const char *cmd_name, int argc, char *argv[])
{
    demo_app_t *app = (demo_app_t *)user;
    (void)cmd_name;

    if (argc < 1)
    {
        printf("LED is %s (usage: $LED,0 or $LED,1)\n", app->led_on ? "ON" : "OFF");
        return;
    }

    if (strcmp(argv[0], "1") == 0)
    {
        app->led_on = true;
        puts("LED -> ON");
    }
    else if (strcmp(argv[0], "0") == 0)
    {
        app->led_on = false;
        puts("LED -> OFF");
    }
    else
    {
        printf("Invalid LED state: %s (expected 0 or 1)\n", argv[0]);
    }
}

static void cmd_echo(void *user, const char *cmd_name, int argc, char *argv[])
{
    (void)user;
    printf("cmd: %s, argc: %d\n", cmd_name, argc);
    for (int i = 0; i < argc; i++)
    {
        printf("  argv[%d]: %s\n", i, argv[i]);
    }
}

TINYCMD_EXPORT(HELP, cmd_help, "List all registered commands");
TINYCMD_EXPORT(PING, cmd_ping, "Respond with PONG");
TINYCMD_EXPORT(LED, cmd_led, "Control virtual LED: $LED,<0|1>");
TINYCMD_EXPORT(ECHO, cmd_echo, "Print parsed arguments: $ECHO,a,b,c");

static void on_command(void *user, const char *cmd_name, int argc, char *argv[])
{
    demo_app_t *app = (demo_app_t *)user;
    app->cmd_count++;

    if (tinycmd_execute(user, cmd_name, argc, argv) != 0)
    {
        printf("Unknown command: %s (try $HELP)\n", cmd_name);
    }

    putchar('\n');
}

int main(void)
{
    uint8_t parser_buffer[256];
    tinycmd_ctx_t parser;
    demo_app_t app = {false, 0u};
    char line[256];

    if (tinycmd_init(&parser, parser_buffer, (uint16_t)sizeof(parser_buffer), on_command, &app) != 0)
    {
        fprintf(stderr, "tinycmd init failed\n");
        return 1;
    }

    puts("tinycmd PC terminal example");
    puts("Input examples: $HELP, $PING, $LED,1, $ECHO,10,20");
    puts("Input exit or quit to leave.");
    putchar('\n');

    while (1)
    {
        fputs("> ", stdout);
        fflush(stdout);

        if (fgets(line, (int)sizeof(line), stdin) == NULL)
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
