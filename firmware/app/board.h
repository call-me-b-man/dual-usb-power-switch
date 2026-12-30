#ifndef BOARD_H
#define BOARD_H

#include <stdint.h>
#include <stdbool.h>

bool board_init(void);
void board_enter_isp(void);
uint32_t board_millis(void);
void board_unique_id(uint8_t id[12]);

enum { POWER_PC = 1, POWER_EXT = 2, POWER_ALL = 3 };
uint8_t board_power_available(void);
uint8_t board_power_state(void);
bool board_power_write(uint8_t mask, uint8_t value);

bool board_uart_set_baud(uint32_t baud);
uint32_t board_uart_baud(void);
uint32_t board_uart_errors(void);
bool board_uart_tx_ready(void);
void board_uart_put(uint8_t byte);
unsigned board_uart_read(uint8_t *dst, unsigned limit);
void board_uart_discard(void);

#endif
