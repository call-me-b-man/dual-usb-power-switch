#pragma once
#include <stdint.h>

#define POWER_REPORT_SIZE 64
enum { CMD_STATUS = 1, CMD_SET_POWER = 2, CMD_ENTER_ISP = 0x7F };
enum { STATUS_OK, STATUS_BAD_FRAME, STATUS_BAD_CMD, STATUS_BAD_MASK, STATUS_UNMAPPED };

void power_reply(const uint8_t *request, unsigned size, uint8_t reply[POWER_REPORT_SIZE]);
