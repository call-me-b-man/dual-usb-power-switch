#include "composite.h"
#include "board.h"
#include "board_config.h"
#include "power_protocol.h"
#include "tusb.h"

/* Both class callbacks run in tud_task_ext, never in the UART ISR. */
#define REPLY_DEPTH 4U
static uint8_t replies[REPLY_DEPTH][POWER_REPORT_SIZE];
static unsigned first, count;
static uint32_t rejected;
static uint32_t pending_baud;
static bool invalid_format;

#if BOARD_USB_ISP
/* Only the completion of THIS IN packet commits the transition. */
static enum { NORMAL, QUEUED, ACKED, DETACHED, RESETTING } upgrade;
static uint32_t detached_at;

static bool isp_ack(const uint8_t *p, uint16_t n)
{
    return n == POWER_REPORT_SIZE && p[0] == 0x5A && p[1] == 1 &&
           p[3] == CMD_ENTER_ISP && p[4] == STATUS_OK;
}

void tud_hid_report_complete_cb(uint8_t itf, const uint8_t *p, uint16_t n)
{
    if (!itf && upgrade == QUEUED && isp_ack(p, POWER_REPORT_SIZE))
        upgrade = n == POWER_REPORT_SIZE ? ACKED : NORMAL;
}

void tud_hid_report_failed_cb(uint8_t itf, hid_report_type_t type,
                              const uint8_t *p, uint16_t n)
{
    (void)n;
    if (!itf && type == HID_REPORT_TYPE_INPUT && upgrade == QUEUED &&
        isp_ack(p, POWER_REPORT_SIZE)) upgrade = NORMAL;
}
#endif

uint32_t tusb_time_millis_api(void) { return board_millis(); }

bool composite_init(void)
{
    const tusb_rhport_init_t config = { .role = TUSB_ROLE_DEVICE, .speed = TUSB_SPEED_FULL };
    return tusb_init(0, &config);
}

void tud_mount_cb(void)
{
#if BOARD_USB_ISP
    if (upgrade == QUEUED) upgrade = NORMAL;
#endif
    first = count = 0;
    pending_baud = 0;
    invalid_format = false;
    board_uart_discard();
}

void tud_cdc_line_coding_cb(uint8_t itf, const cdc_line_coding_t *line)
{
    if (itf || !board_uart_baud()) return;
    invalid_format = line->data_bits != 8 || line->parity || line->stop_bits ||
                     line->bit_rate < 1200 || line->bit_rate > 460800;
    pending_baud = invalid_format ? 0 : line->bit_rate;
}

static void make_reply(const uint8_t *p, uint16_t size, uint8_t *out)
{
    power_reply(p, size, out);
    for (unsigned i = 0; i < 4; i++) out[16+i] = (uint8_t)(rejected >> (8*i));
#if BOARD_USB_ISP
    out[21] = 1; /* HID updater protocol version */
#endif
    out[20] = invalid_format ? 1 : pending_baud ? 2 : 0;
}

void tud_hid_set_report_cb(uint8_t itf, uint8_t id, hid_report_type_t type,
                           const uint8_t *p, uint16_t size)
{
    if (itf || id || type != HID_REPORT_TYPE_OUTPUT || !p) return;
#if BOARD_USB_ISP
    if (upgrade != NORMAL) { ++rejected; return; }
#endif
    if (count == REPLY_DEPTH) {
        ++rejected; /* No response slot: never apply an unacknowledgeable write. */
        return;
    }
    uint8_t *reply = replies[(first + count) % REPLY_DEPTH];
    make_reply(p, size, reply);
#if BOARD_USB_ISP
    if (isp_ack(reply, POWER_REPORT_SIZE)) upgrade = QUEUED;
#endif
    ++count;
}

uint16_t tud_hid_get_report_cb(uint8_t itf, uint8_t id, hid_report_type_t type,
                              uint8_t *buf, uint16_t len)
{
    if (itf || id || type != HID_REPORT_TYPE_INPUT) return 0;
    static const uint8_t query[POWER_REPORT_SIZE] = { 0xA5, 1, 0, CMD_STATUS };
    uint8_t snapshot[POWER_REPORT_SIZE];
    make_reply(query, sizeof(query), snapshot);
    if (len > sizeof(snapshot)) len = sizeof(snapshot);
    memcpy(buf, snapshot, len);
    return len;
}

static void cdc_poll(void)
{
    uint8_t data[64];
    uint32_t space = tud_cdc_write_available();
    if (space > sizeof(data)) space = sizeof(data);
    unsigned n;
    if (board_uart_baud()) {
        if (pending_baud && board_uart_set_baud(pending_baud)) pending_baud = 0;
        if (!pending_baud && !invalid_format && board_uart_tx_ready() && tud_cdc_available()) {
            int32_t byte = tud_cdc_read_char();
            if (byte >= 0) board_uart_put((uint8_t)byte);
        }
        n = board_uart_read(data, space);
    } else {
        n = space ? tud_cdc_read(data, space) : 0;
    }
    if (n) tud_cdc_write(data, n);
    tud_cdc_write_flush();
}

void composite_poll(void)
{
#if BOARD_USB_ISP
    if (upgrade == RESETTING) return;
    if (upgrade == DETACHED) {
        if ((uint32_t)(board_millis() - detached_at) >= 60U) {
            upgrade = RESETTING;
            board_enter_isp();
        }
        return;
    }
#endif
    tud_task_ext(0, false);
#if BOARD_USB_ISP
    if (upgrade == ACKED) {
        board_power_write(board_power_available(), 0);
        tud_disconnect();
        detached_at = board_millis();
        upgrade = DETACHED;
        return;
    }
#endif
    if (!tud_ready()) return;
    if (count && tud_hid_ready() && tud_hid_report(0, replies[first], POWER_REPORT_SIZE)) {
        first = (first + 1U) % REPLY_DEPTH;
        --count;
    }
    if (tud_cdc_ready()) cdc_poll();
}
