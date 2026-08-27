#include "tinycmd.h"
#include "main.h"

#include <stdbool.h>
#include <stdint.h>

/*
 * STM32 HAL UART example.
 *
 * Usage:
 * 1. Copy this file into a STM32CubeMX HAL project.
 * 2. Make sure tinycmd.c and tinycmd.h are included by the project.
 * 3. Call tinycmd_uart_demo_start() after MX_USARTx_UART_Init().
 * 4. Send commands through UART, for example: $LED,1\r
 *
 * By default this example uses huart1. Override it before including/building
 * this file if your project uses another UART handle:
 *
 *     #define TINYCMD_UART_HANDLE huart2
 */

#ifndef TINYCMD_UART_HANDLE
#define TINYCMD_UART_HANDLE huart1
#endif

#ifndef TINYCMD_UART_RX_BUFFER_SIZE
#define TINYCMD_UART_RX_BUFFER_SIZE 128u
#endif

#ifndef TINYCMD_UART_TX_TIMEOUT_MS
#define TINYCMD_UART_TX_TIMEOUT_MS 100u
#endif

extern UART_HandleTypeDef TINYCMD_UART_HANDLE;

static tinycmd_ctx_t s_tinycmd;
static uint8_t s_tinycmd_buffer[TINYCMD_UART_RX_BUFFER_SIZE];
static uint8_t s_uart_rx_byte;
static bool s_tinycmd_started;

static uint16_t cstr_len(const char *s)
{
    uint16_t len = 0;

    while (s[len] != '\0')
    {
        len++;
    }

    return len;
}

static void uart_write(const char *s)
{
    HAL_UART_Transmit(&TINYCMD_UART_HANDLE,
                      (uint8_t *)s,
                      cstr_len(s),
                      TINYCMD_UART_TX_TIMEOUT_MS);
}

static void uart_write_uint(uint32_t value)
{
    char digits[10];
    uint32_t i = 0;

    if (value == 0u)
    {
        uart_write("0");
        return;
    }

    while (value > 0u && i < sizeof(digits))
    {
        digits[i++] = (char)('0' + (value % 10u));
        value /= 10u;
    }

    while (i > 0u)
    {
        char ch[2];

        ch[0] = digits[--i];
        ch[1] = '\0';
        uart_write(ch);
    }
}

static void tinycmd_uart_demo_callback(const char *cmd_name, int argc, char *argv[])
{
    uart_write("\r\ncmd: ");
    uart_write(cmd_name);
    uart_write("\r\nargc: ");
    uart_write_uint((uint32_t)argc);
    uart_write("\r\n");

    for (int i = 0; i < argc; i++)
    {
        uart_write("argv[");
        uart_write_uint((uint32_t)i);
        uart_write("]: ");
        uart_write(argv[i]);
        uart_write("\r\n");
    }

    uart_write("> ");
}

void tinycmd_uart_demo_start(void)
{
    if (tinycmd_init(&s_tinycmd,
                     s_tinycmd_buffer,
                     sizeof(s_tinycmd_buffer),
                     tinycmd_uart_demo_callback) != 0)
    {
        return;
    }

    s_tinycmd_started = true;

    uart_write("\r\ntinycmd STM32 HAL UART demo\r\n");
    uart_write("Input example: $LED,1\r\n");
    uart_write("> ");

    HAL_UART_Receive_IT(&TINYCMD_UART_HANDLE, &s_uart_rx_byte, 1u);
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    if (huart != &TINYCMD_UART_HANDLE || !s_tinycmd_started)
    {
        return;
    }

    tinycmd_feed_byte(&s_tinycmd, s_uart_rx_byte);
    HAL_UART_Receive_IT(&TINYCMD_UART_HANDLE, &s_uart_rx_byte, 1u);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart != &TINYCMD_UART_HANDLE || !s_tinycmd_started)
    {
        return;
    }

    HAL_UART_Receive_IT(&TINYCMD_UART_HANDLE, &s_uart_rx_byte, 1u);
}
