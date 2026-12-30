#pragma once
#include "../ch32f6_pins.h"

#define BOARD_PC_POWER_PIN    PIN_NONE
#define BOARD_PC_ACTIVE_HIGH  1
#define BOARD_EXT_POWER_PIN   PIN_NONE
#define BOARD_EXT_ACTIVE_HIGH 1

/* 0: CDC loopback; 1: USART2 TX=PA2, RX=PA3 (8N1). */
#define BOARD_UART_BRIDGE 0

/* Development IDs only; set the assigned VID/PID before distribution. */
#define BOARD_USB_VID 0xCAFE
#define BOARD_USB_PID 0x4005
#define BOARD_USB_MAX_MA 100

#define BOARD_USB_ISP 0
