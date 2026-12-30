#pragma once
#include "../ch32f6_pins.h"

#define BOARD_PC_POWER_PIN    PIN_PB1
#define BOARD_PC_ACTIVE_HIGH  1
#define BOARD_EXT_POWER_PIN   PIN_PA7
#define BOARD_EXT_ACTIVE_HIGH 1

/* 0: CDC loopback; 1: USART2 TX=PA2, RX=PA3 (8N1). */
#ifdef HID_LOADER
#define BOARD_UART_BRIDGE 0
#else
#define BOARD_UART_BRIDGE 1
#endif

/* Development IDs only; set the assigned VID/PID before distribution. */
#define BOARD_USB_VID 0xCAFE
#define BOARD_USB_PID 0x4005
#define BOARD_USB_MAX_MA 100

/* CH32_52770 V1.0: EN_A=PB1, EN_B=PA7. USB1 also powers the MCU. */
#define BOARD_USB_ISP 1
#define BOARD_BOOT_PID 0x4006
