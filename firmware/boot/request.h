#pragma once
#include <stdint.h>

/* Kept out of both stacks and startup zeroing by the linker. */
extern volatile uint32_t __mailbox[2];
#define UPDATE_REQUEST 0x49535031U
