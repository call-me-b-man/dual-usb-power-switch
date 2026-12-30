#include "board.h"
#include "board_config.h"
#include "ch32v20x.h"

#define SYSTICK_ENABLE (1U << 0)
#define SYSTICK_RELOAD (1U << 4)
#define SYSTICK_INIT   (1U << 5)

#define VALID_PIN(P) ((P) == PIN_NONE || (P) == PIN_PB1 || ((P) >= 0 && (P) <= 7))
#define UART_CONFLICT(P) (BOARD_UART_BRIDGE && ((P) == PIN_PA2 || (P) == PIN_PA3))
_Static_assert(VALID_PIN(BOARD_PC_POWER_PIN) && VALID_PIN(BOARD_EXT_POWER_PIN),
               "Choose PA0..7 or PB1; USB, debug, boot and oscillator pins are reserved");
_Static_assert(BOARD_PC_POWER_PIN == PIN_NONE || BOARD_PC_POWER_PIN != BOARD_EXT_POWER_PIN,
               "Power pins must be distinct");
_Static_assert(!UART_CONFLICT(BOARD_PC_POWER_PIN) && !UART_CONFLICT(BOARD_EXT_POWER_PIN),
               "PA2/PA3 belong to USART2 when bridging");
_Static_assert((BOARD_UART_BRIDGE == 0 || BOARD_UART_BRIDGE == 1) &&
               (BOARD_PC_ACTIVE_HIGH == 0 || BOARD_PC_ACTIVE_HIGH == 1) &&
               (BOARD_EXT_ACTIVE_HIGH == 0 || BOARD_EXT_ACTIVE_HIGH == 1),
               "Boolean board options must be 0 or 1");

typedef struct {
    uint8_t pin;
    bool high;
    uint8_t channel;
} power_pin_t;

static const power_pin_t outputs[] = {
    { BOARD_PC_POWER_PIN, BOARD_PC_ACTIVE_HIGH, POWER_PC },
    { BOARD_EXT_POWER_PIN, BOARD_EXT_ACTIVE_HIGH, POWER_EXT }
};
static uint8_t state;

uint8_t board_power_available(void)
{
    return (BOARD_PC_POWER_PIN != PIN_NONE ? POWER_PC : 0) |
           (BOARD_EXT_POWER_PIN != PIN_NONE ? POWER_EXT : 0);
}

uint8_t board_power_state(void) { return state; }

static void drive(const power_pin_t *p, bool on, bool init)
{
    GPIO_TypeDef *port = p->pin == PIN_PB1 ? GPIOB : GPIOA;
    uint16_t bit = 1U << (p->pin & 15);
    /* Preload the inactive level before switching from input to output. */
    if (on == p->high) port->BSHR = bit;
    else port->BCR = bit;
    if (init) {
        GPIO_InitTypeDef cfg = { .GPIO_Pin = bit, .GPIO_Speed = GPIO_Speed_2MHz,
                                 .GPIO_Mode = GPIO_Mode_Out_PP };
        GPIO_Init(port, &cfg);
    }
}

bool board_power_write(uint8_t mask, uint8_t value)
{
    if (!mask || (mask & ~board_power_available()) || (value & ~mask)) return false;
    /* Turn off selected loads before turning any on. */
    for (unsigned on = 0; on <= 1; ++on) {
        for (unsigned i = 0; i < sizeof(outputs)/sizeof(outputs[0]); ++i) {
            const power_pin_t *p = &outputs[i];
            if ((mask & p->channel) && !!(value & p->channel) == on) drive(p, on, false);
        }
    }
    state = (state & ~mask) | value;
    return true;
}

void board_unique_id(uint8_t id[12])
{
    const volatile uint8_t *uid = (const volatile uint8_t *)0x1FFFF7E8U;
    for (unsigned i = 0; i < 12; ++i) id[i] = uid[i];
}

static void uart_init(void);

bool board_init(void)
{
    RCC_APB2PeriphClockCmd(RCC_APB2Periph_GPIOA | RCC_APB2Periph_GPIOB, ENABLE);
    for (unsigned i = 0; i < sizeof(outputs)/sizeof(outputs[0]); ++i) {
        if (outputs[i].pin != PIN_NONE) drive(&outputs[i], false, true);
    }
    SystemCoreClockUpdate();
    if (SystemCoreClock != 48000000U) return false;
    RCC_USBCLKConfig(RCC_USBCLKSource_PLLCLK_Div1);
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USB, ENABLE);
    EXTEN->EXTEN_CTR &= ~(EXTEN_USBD_LS | EXTEN_USBD_PU_EN);
    /* Free-running 6 MHz counter, HCLK/8. */
    SysTick->CTLR = 0;
    SysTick->SR = 0;
    SysTick->CNT = 0;
    SysTick->CMP = UINT32_MAX;
    SysTick->CTLR = SYSTICK_INIT | SYSTICK_RELOAD | SYSTICK_ENABLE;
    uart_init();
    return true;
}

uint32_t board_millis(void)
{
    static uint32_t last, ms;
    uint32_t elapsed = ((uint32_t)SysTick->CNT - last) / 6000U;
    last += elapsed * 6000U;
    ms += elapsed;
    return ms;
}

#if BOARD_UART_BRIDGE
/* Single producer (USART2 ISR), single consumer (main). Indices wrap at 256. */
static volatile uint8_t rx[256], head, tail;
static volatile uint32_t errors;
static uint32_t baud_rate;

void board_uart_isr(void)
{
    uint16_t flags = USART2->STATR;
    uint8_t byte = USART2->DATAR;
    if (flags & (USART_STATR_ORE | USART_STATR_FE | USART_STATR_NE | USART_STATR_PE)) {
        ++errors;
        return;
    }
    if (!(flags & USART_STATR_RXNE)) return;
    uint8_t next = (uint8_t)(head + 1U);
    if (next == tail) {
        ++errors;
        return;
    }
    rx[head] = byte;
    head = next;
}

bool board_uart_set_baud(uint32_t baud)
{
    if (baud < 1200 || baud > 460800) return false;
    if (baud == baud_rate) return true;
    if (baud_rate && !(USART2->STATR & USART_STATR_TC)) return false;
    /* Both WCH 48 MHz profiles use APB1 = HCLK/2. */
    USART2->BRR = (SystemCoreClock / 2U + baud / 2U) / baud;
    baud_rate = baud;
    return true;
}

static void uart_init(void)
{
    RCC_APB1PeriphClockCmd(RCC_APB1Periph_USART2, ENABLE);
    GPIO_InitTypeDef cfg = { .GPIO_Pin = GPIO_Pin_3, .GPIO_Speed = GPIO_Speed_10MHz,
                             .GPIO_Mode = GPIO_Mode_IPU };
    GPIO_Init(GPIOA, &cfg);
    board_uart_set_baud(115200);
    USART2->CTLR1 = USART_CTLR1_RE | USART_CTLR1_TE | USART_CTLR1_UE | USART_CTLR1_RXNEIE;
    cfg.GPIO_Pin = GPIO_Pin_2;
    cfg.GPIO_Mode = GPIO_Mode_AF_PP;
    GPIO_Init(GPIOA, &cfg);
    NVIC_EnableIRQ(USART2_IRQn);
}

uint32_t board_uart_baud(void) { return baud_rate; }
uint32_t board_uart_errors(void) { return errors; }
bool board_uart_tx_ready(void) { return !!(USART2->STATR & USART_STATR_TXE); }
void board_uart_put(uint8_t byte) { USART2->DATAR = byte; }
void board_uart_discard(void) { tail = head; }
unsigned board_uart_read(uint8_t *dst, unsigned limit)
{
    unsigned n = 0;
    while (n < limit && tail != head) {
        dst[n++] = rx[tail];
        ++tail;
    }
    return n;
}
#else
static void uart_init(void) {}
uint32_t board_uart_baud(void) { return 0; }
uint32_t board_uart_errors(void) { return 0; }
bool board_uart_set_baud(uint32_t baud) { (void)baud; return false; }
bool board_uart_tx_ready(void) { return false; }
void board_uart_put(uint8_t byte) { (void)byte; }
void board_uart_discard(void) {}
unsigned board_uart_read(uint8_t *dst, unsigned limit) { (void)dst; (void)limit; return 0; }
#endif
