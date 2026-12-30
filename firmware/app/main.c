#include "board.h"

#include "composite.h"

/* Visible in GDB even when size optimization is enabled. */
volatile uint32_t heartbeat_count;

int main(void)
{
    if (!board_init() || !composite_init()) {
        for (;;) { /* No USB attach if the 48 MHz clock is unavailable. */ }
    }
    uint32_t last = board_millis();
    for (;;) {
        composite_poll();
        uint32_t now = board_millis();
        if ((uint32_t)(now - last) >= 1000U) {
            last += 1000U;
            ++heartbeat_count;
        }
    }
}
