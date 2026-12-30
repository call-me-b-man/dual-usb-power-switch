#include "board.h"
#include "ch32v20x.h"
#include "request.h"

__attribute__((section(".image_id"), used))
static const char board_id[4] = { 'A', 'I', '0', '1' };

void board_enter_isp(void)
{
    RCC->RSTSCKR |= RCC_RMVF;
    __mailbox[1] = ~UPDATE_REQUEST;
    __mailbox[0] = UPDATE_REQUEST;
    __asm volatile ("fence rw,rw" ::: "memory");
    NVIC_SystemReset();
    for (;;) {}
}
