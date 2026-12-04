#include "tinycmd.h"
#include "main.h"

#include <stdbool.h>
#include <stdint.h>

/*
 * STM32 HAL UART example (ISR + SPSC RingBuffer + Main-Loop Parsing).
 *
 * Why RingBuffer instead of parsing/transmitting directly in HAL_UART_RxCpltCallback?
 * 1. HAL_UART_Transmit() is blocking and relies on SysTick (HAL_GetTick()); calling it
 *    from UART ISR can deadlock if UART IRQ priority >= SysTick priority.
 * 2. Slow work inside UART RX ISR delays re-arming HAL_UART_Receive_IT() and causes
 *    UART Overrun Error (ORE) byte drops.
 *
 * Usage:
 * 1. Copy this file into an STM32CubeMX HAL project along with src/tinycmd.{h,c}.
 * 2. Call tinycmd_uart_demo_start() once after MX_USARTx_UART_Init().
 * 3. Call tinycmd_uart_demo_poll() repeatedly inside main()'s while (1) loop
 *    (or from a dedicated RTOS task).
 * 4. Send commands over UART, for example: $LED,1\r
 *
 * Override the UART handle before building if needed:
 *     #define TINYCMD_UART_HANDLE huart2
 */

#ifndef TINYCMD_UART_HANDLE
    #define TINYCMD_UART_HANDLE huart1
#endif

#ifndef TINYCMD_UART_CMD_BUFFER_SIZE
    #define TINYCMD_UART_CMD_BUFFER_SIZE 128u
#endif

/* Must be a power of 2 (e.g. 64, 128, 256, 512) */
#ifndef TINYCMD_UART_RING_SIZE
    #define TINYCMD_UART_RING_SIZE 256u
#endif

#ifndef TINYCMD_UART_TX_TIMEOUT_MS
    #define TINYCMD_UART_TX_TIMEOUT_MS 100u
#endif

/* Compile-time check that TINYCMD_UART_RING_SIZE is a power of two >= 2 */
typedef char tinycmd_ring_size_must_be_pow2[
    ((TINYCMD_UART_RING_SIZE >= 2u) &&
     ((TINYCMD_UART_RING_SIZE & (TINYCMD_UART_RING_SIZE - 1u)) == 0u)) ? 1 : -1];

#define TINYCMD_RING_MASK (TINYCMD_UART_RING_SIZE - 1u)

extern UART_HandleTypeDef TINYCMD_UART_HANDLE;

static tinycmd_ctx_t s_tinycmd;
static uint8_t s_tinycmd_buffer[TINYCMD_UART_CMD_BUFFER_SIZE];
static uint8_t s_uart_rx_byte;
static volatile bool s_tinycmd_started;

/* Single-Producer (UART ISR) / Single-Consumer (main loop) RingBuffer */
static uint8_t s_rx_ring[TINYCMD_UART_RING_SIZE];
static volatile uint16_t s_rx_head; /* Written only by ISR */
static volatile uint16_t s_rx_tail; /* Written only by main loop */
static volatile uint32_t s_rx_dropped;

static uint16_t cstr_len(const char *s)
{
    uint16_t len = 0u;

    while (s[len] != '\0')
    {
        len++;
    }

    return len;
}

static void uart_write(UART_HandleTypeDef *huart, const char *s)
{
    (void)HAL_UART_Transmit(huart,
                            (uint8_t *)(uintptr_t)s,
                            cstr_len(s),
                            TINYCMD_UART_TX_TIMEOUT_MS);
}

static void uart_write_uint(UART_HandleTypeDef *huart, uint32_t value)
{
    char digits[10];
    uint32_t i = 0u;

    if (value == 0u)
    {
        uart_write(huart, "0");
        return;
    }

    while (value > 0u && i < (uint32_t)sizeof(digits))
    {
        digits[i++] = (char)('0' + (value % 10u));
        value /= 10u;
    }

    while (i > 0u)
    {
        char ch[2];

        ch[0] = digits[--i];
        ch[1] = '\0';
        uart_write(huart, ch);
    }
}

static void ring_push_isr(uint8_t byte)
{
    uint16_t head = s_rx_head;
    uint16_t next_head = (uint16_t)((head + 1u) & TINYCMD_RING_MASK);

    if (next_head == s_rx_tail)
    {
        s_rx_dropped++;
        return;
    }

    s_rx_ring[head] = byte;
    s_rx_head = next_head;
}

static uint16_t ring_pop_chunk(uint8_t *dst, uint16_t max_len)
{
    uint16_t count = 0u;
    uint16_t tail = s_rx_tail;
    uint16_t head = s_rx_head;

    while (tail != head && count < max_len)
    {
        dst[count++] = s_rx_ring[tail];
        tail = (uint16_t)((tail + 1u) & TINYCMD_RING_MASK);
    }

    s_rx_tail = tail;
    return count;
}

/* Executes in main-loop / task context (safe to call HAL_UART_Transmit) */
static void tinycmd_uart_demo_callback(void *user, const char *cmd_name, int argc, char *argv[])
{
    UART_HandleTypeDef *huart = (UART_HandleTypeDef *)user;

    uart_write(huart, "\r\ncmd: ");
    uart_write(huart, cmd_name);
    uart_write(huart, "\r\nargc: ");
    uart_write_uint(huart, (uint32_t)argc);
    uart_write(huart, "\r\n");

    for (int i = 0; i < argc; i++)
    {
        uart_write(huart, "argv[");
        uart_write_uint(huart, (uint32_t)i);
        uart_write(huart, "]: ");
        uart_write(huart, argv[i]);
        uart_write(huart, "\r\n");
    }

    uart_write(huart, "> ");
}

void tinycmd_uart_demo_start(void)
{
    s_rx_head = 0u;
    s_rx_tail = 0u;
    s_rx_dropped = 0u;

    if (tinycmd_init(&s_tinycmd,
                     s_tinycmd_buffer,
                     (uint16_t)sizeof(s_tinycmd_buffer),
                     tinycmd_uart_demo_callback,
                     &TINYCMD_UART_HANDLE) != 0)
    {
        return;
    }

    s_tinycmd_started = true;

    uart_write(&TINYCMD_UART_HANDLE, "\r\ntinycmd STM32 HAL UART demo\r\n");
    uart_write(&TINYCMD_UART_HANDLE, "Input example: $LED,1\r\n");
    uart_write(&TINYCMD_UART_HANDLE, "> ");

    (void)HAL_UART_Receive_IT(&TINYCMD_UART_HANDLE, &s_uart_rx_byte, 1u);
}

void tinycmd_uart_demo_poll(void)
{
    uint8_t chunk[32];
    uint16_t n;

    if (!s_tinycmd_started)
    {
        return;
    }

    do
    {
        n = ring_pop_chunk(chunk, (uint16_t)sizeof(chunk));
        if (n > 0u)
        {
            tinycmd_feed_chunk(&s_tinycmd, chunk, n);
        }
    } while (n == (uint16_t)sizeof(chunk));
}

uint32_t tinycmd_uart_demo_dropped_bytes(void)
{
    return s_rx_dropped;
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart)
{
    uint8_t rx_byte;

    if (huart != &TINYCMD_UART_HANDLE || !s_tinycmd_started)
    {
        return;
    }

    rx_byte = s_uart_rx_byte;

    /* Re-arm UART RX interrupt immediately to minimize ORE window */
    (void)HAL_UART_Receive_IT(&TINYCMD_UART_HANDLE, &s_uart_rx_byte, 1u);

    ring_push_isr(rx_byte);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart)
{
    if (huart != &TINYCMD_UART_HANDLE || !s_tinycmd_started)
    {
        return;
    }

    (void)HAL_UART_Receive_IT(&TINYCMD_UART_HANDLE, &s_uart_rx_byte, 1u);
}
