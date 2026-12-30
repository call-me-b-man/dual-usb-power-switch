/* D6 startup sets CSR 0x804 = 3. QingKe HWSTK saves the caller context.
 * Use ordinary ABI calls, not a second GCC interrupt frame. */
#include "board_config.h"
.section .text.usb_irq,"ax",@progbits
.balign 4
.global USB_HP_CAN1_TX_IRQHandler
.global USB_LP_CAN1_RX0_IRQHandler
.global USBWakeUp_IRQHandler
USB_HP_CAN1_TX_IRQHandler:
USB_LP_CAN1_RX0_IRQHandler:
USBWakeUp_IRQHandler:
    li a0, 0
    call dcd_int_handler
    mret

#if BOARD_UART_BRIDGE
.balign 4
.global USART2_IRQHandler
USART2_IRQHandler:
    call board_uart_isr
    mret
#endif
