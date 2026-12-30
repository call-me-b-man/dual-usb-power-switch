#include "board.h"
#include "ch32v20x.h"
#include "request.h"
#include "update.h"
#include "tusb.h"

/* D6 startup calls this hook before any peripheral setup and before MRET.
 * Jump into the application reset vector while still in machine mode. */
void __real_SystemInit(void);
void __wrap_SystemInit(void)
{
    bool requested = (RCC->RSTSCKR & RCC_SFTRSTF) &&
                     __mailbox[0] == UPDATE_REQUEST && __mailbox[1] == ~UPDATE_REQUEST;
    __mailbox[0] = __mailbox[1] = 0;
    RCC->RSTSCKR |= RCC_RMVF;
    if (!requested && image_valid()) {
        __asm volatile ("csrci mstatus,8\n fence.i\n jr %0" :: "r"(APP_OFFSET) : "memory");
        __builtin_unreachable();
    }
    __real_SystemInit();
}

uint32_t tusb_time_millis_api(void) { return board_millis(); }
static uint8_t response[64];
static enum { IDLE, PENDING, SENDING, COMPLETE } state;
void tud_mount_cb(void) { state = IDLE; }
uint16_t tud_hid_get_report_cb(uint8_t itf, uint8_t id, hid_report_type_t type,
                               uint8_t *data, uint16_t n)
{
    (void)itf; (void)id; (void)type; (void)data; (void)n;
    return 0;
}
void tud_hid_set_report_cb(uint8_t itf, uint8_t id, hid_report_type_t type,
                           const uint8_t *data, uint16_t n)
{
    if (itf || id || type != HID_REPORT_TYPE_OUTPUT || state != IDLE) return;
    update_report(data, n, response);
    state = PENDING;
}
void tud_hid_report_complete_cb(uint8_t itf, const uint8_t *p, uint16_t n)
{
    if (itf || state != SENDING) return;
    state = n == 64 && p[3] == FINISH && p[4] == OK ? COMPLETE : IDLE;
}
void tud_hid_report_failed_cb(uint8_t itf, hid_report_type_t type, const uint8_t *p, uint16_t n)
{
    (void)p; (void)n;
    if (!itf && type == HID_REPORT_TYPE_INPUT) state = IDLE;
}
int main(void)
{
    const tusb_rhport_init_t config = { .role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_FULL };
    if (!board_init() || !tusb_init(0, &config)) for (;;) {}
    while (state != COMPLETE) {
        tud_task_ext(0, false);
        if (state == PENDING && tud_hid_ready() && tud_hid_report(0, response, 64))
            state = SENDING;
    }
    tud_disconnect();
    uint32_t start = board_millis();
    while ((uint32_t)(board_millis() - start) < 60U) {}
    NVIC_SystemReset();
    for (;;) {}
}
