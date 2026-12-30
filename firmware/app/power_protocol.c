#include "power_protocol.h"
#include "board.h"
#include "board_config.h"
#include <string.h>

static uint8_t execute(const uint8_t *p, unsigned size)
{
    if (size != POWER_REPORT_SIZE || p[0] != 0xA5 || p[1] != 1) return STATUS_BAD_FRAME;
#if BOARD_USB_ISP
    if (p[3] == CMD_ENTER_ISP) {
        if (p[4] != 'I' || p[5] != 'S' || p[6] != 'P' || p[7] != '!') return STATUS_BAD_FRAME;
        for (unsigned i = 8; i < size; ++i) if (p[i]) return STATUS_BAD_FRAME;
        return STATUS_OK;
    }
#endif
    for (unsigned i = 6; i < size; i++) {
        if (p[i]) return STATUS_BAD_FRAME;
    }
    uint8_t mask = p[4], value = p[5];
    if (p[3] == CMD_STATUS) return (mask || value) ? STATUS_BAD_FRAME : STATUS_OK;
    if (p[3] != CMD_SET_POWER) return STATUS_BAD_CMD;
    if (!mask || (mask & ~POWER_ALL) || (value & ~mask)) return STATUS_BAD_MASK;
    return board_power_write(mask, value) ? STATUS_OK : STATUS_UNMAPPED;
}

static void put_u32(uint8_t *p, uint32_t value)
{
    for (unsigned i = 0; i < 4; i++) p[i] = (uint8_t)(value >> (8 * i));
}

void power_reply(const uint8_t *request, unsigned size, uint8_t reply[POWER_REPORT_SIZE])
{
    memset(reply, 0, POWER_REPORT_SIZE);
    reply[0] = 0x5A;
    reply[1] = 1;
    reply[2] = size > 2 ? request[2] : 0;
    reply[3] = size > 3 ? request[3] : 0;
    reply[4] = execute(request, size);
    reply[5] = board_power_available();
    reply[6] = board_power_state();
    reply[7] = board_uart_baud() != 0;
    put_u32(reply + 8, board_uart_baud());
    put_u32(reply + 12, board_uart_errors());
}
