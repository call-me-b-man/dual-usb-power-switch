/* Native software fixture. Only the physical DCD and board are replaced.
 * Events pass through the production TinyUSB queue, control, CDC and HID code. */
#include <stdio.h>
#include <string.h>
#include "board.h"
#include "board_config.h"
#if BOARD_USB_ISP != 1
#error Expected ai_v1 USB ISP
#endif
#include "composite.h"
#include "tusb.h"
#include "device/dcd.h"

typedef struct {
    uint8_t *buf;
    tu_fifo_t *fifo;
    uint16_t size;
    bool open, armed;
} endpoint_t;
static endpoint_t ep[256];
static bool fault;
static uint8_t state;

static uint32_t tick, disconnected_at, entered_at;
static unsigned disconnects, entries;
static bool unsafe_entry;
uint32_t board_millis(void) { return tick; }
void board_enter_isp(void)
{
    if (!entries++) entered_at = tick;
    unsafe_entry |= state != 0 || disconnects != 1;
    fprintf(stderr, "enter t=%u state=%u calls=%u\n", tick, state, entries);
}
void dcd_disconnect(uint8_t port)
{
    if (port) fault = true;
    if (!disconnects++) disconnected_at = tick;
    fprintf(stderr, "disconnect t=%u state=%u calls=%u\n", tick, state, disconnects);
}
void board_unique_id(uint8_t id[12]) { memset(id, 0x11, 12); }
uint8_t board_power_available(void) { return 1; }
uint8_t board_power_state(void) { return state; }
bool board_power_write(uint8_t mask, uint8_t value)
{
    if (mask != 1) return false;
    fprintf(stderr, "power t=%u mask=%u value=%u\n", tick, mask, value);
    state = value;
    return true;
}
uint32_t board_uart_baud(void) { return 0; }
uint32_t board_uart_errors(void) { return 0; }
bool board_uart_set_baud(uint32_t baud) { return false; }
bool board_uart_tx_ready(void) { return false; }
void board_uart_put(uint8_t byte) { fault = true; }
unsigned board_uart_read(uint8_t *dst, unsigned limit) { return 0; }
void board_uart_discard(void) {}

bool dcd_init(uint8_t port, const tusb_rhport_init_t *init) { return port == 0; }
void dcd_int_handler(uint8_t port) {}
bool dcd_edpt_iso_alloc(uint8_t port, uint8_t addr, uint16_t size) { return false; }
bool dcd_edpt_iso_activate(uint8_t port, const tusb_desc_endpoint_t *desc) { return false; }
void dcd_int_enable(uint8_t port) {}
void dcd_int_disable(uint8_t port) {}
void dcd_set_address(uint8_t port, uint8_t addr) {}
void dcd_remote_wakeup(uint8_t port) {}
void dcd_sof_enable(uint8_t port, bool on) {}
void dcd_edpt_stall(uint8_t port, uint8_t addr) { fault = true; }
void dcd_edpt_clear_stall(uint8_t port, uint8_t addr) {}
void dcd_edpt_close_all(uint8_t port) { memset(ep, 0, sizeof(ep)); }
bool dcd_edpt_open(uint8_t port, const tusb_desc_endpoint_t *desc)
{
    endpoint_t *e = &ep[desc->bEndpointAddress];
    if (e->open) return false;
    e->open = true;
    return true;
}
bool dcd_edpt_xfer(uint8_t port, uint8_t addr, uint8_t *buf, uint16_t size, bool isr)
{
    endpoint_t *e = &ep[addr];
    if (e->armed || ((addr & 127) && !e->open)) {
        fault = true;
        return false;
    }
    e->buf = buf;
    e->fifo = NULL;
    e->size = size;
    e->armed = true;
    return true;
}

/* FSDEV submits CDC transfers against a FIFO, unlike HID's linear buffers. */
bool dcd_edpt_xfer_fifo(uint8_t port, uint8_t addr, tu_fifo_t *fifo, uint16_t size, bool isr)
{
    if (!dcd_edpt_xfer(port, addr, NULL, size, isr)) return false;
    ep[addr].fifo = fifo;
    return true;
}

static void poll(void)
{
    for (int i = 0; i < 8; ++i) composite_poll();
}

/* Complete one OUT, or consume and check one IN. */
static bool transfer(uint8_t addr, const uint8_t *data, unsigned n)
{
    endpoint_t *e = &ep[addr];
    if (!e->armed || n > e->size || (n && !e->buf && !e->fifo)) return false;
    if (addr & 128) {
        uint8_t received[256];
        if (n != e->size || n > sizeof(received)) return false;
        if (e->fifo && tu_fifo_read_n(e->fifo, received, n) != n) return false;
        if (n && memcmp(e->fifo ? received : e->buf, data, n)) return false;
    } else if (e->fifo) {
        if (tu_fifo_write_n(e->fifo, data, n) != n) return false;
    } else if (n) {
        memcpy(e->buf, data, n);
    }
    e->armed = false;
    dcd_event_xfer_complete(0, addr, n, XFER_RESULT_SUCCESS, true);
    poll();
    return !fault;
}

static bool set_configuration(void)
{
    if (tud_mounted()) return false;
    const uint8_t setup[8] = {0, 9, 1, 0, 0, 0, 0, 0};
    dcd_event_setup_received(0, setup, true);
    poll();
    return transfer(0x80, NULL, 0) && tud_mounted() && ep[0x81].open &&
           ep[0x02].armed && ep[0x82].open && ep[0x03].armed && ep[0x83].open;
}

static bool configure(void)
{
    dcd_edpt_close_all(0);
    dcd_event_bus_reset(0, TUSB_SPEED_FULL, true);
    poll();
    return set_configuration();
}

static bool hid(uint8_t seq, uint8_t cmd, uint8_t mask, uint8_t value,
                unsigned len, uint8_t result, uint8_t expected_state)
{
    uint8_t req[64] = {0xA5, 1, seq, cmd, mask, value};
    uint8_t resp[64] = {0x5A, 1, seq, cmd, result, 1, expected_state, [21] = 1};
    return transfer(3, req, len) && transfer(0x83, resp, 64);
}

#include "isp_fixture.h"

int main(int argc, char **argv)
{
    if (argc == 2 && !strcmp(argv[1], "isp")) return exercise_isp();
    uint8_t serial[64];
    for (unsigned i = 0; i < sizeof(serial); i++) serial[i] = (uint8_t)(i * 13);
    bool mounted = composite_init() && configure();
    /* Keep CDC IN pending throughout the HID exchange. */
    bool queued = mounted && transfer(2, serial, 63);
    bool reports = queued && ep[0x82].armed &&
                   hid(1, 1, 0, 0, 64, 0, 0) && hid(2, 2, 1, 1, 64, 0, 1) &&
                   hid(3, 2, 3, 0, 64, 4, 1) && hid(4, 2, 1, 0, 6, 1, 1) &&
                   hid(5, 2, 0, 1, 64, 3, 1) && hid(6, 2, 1, 0, 64, 0, 0);
    bool cdc = queued && transfer(0x82, serial, 63);
    unsigned packets = 0;
    while (packets < 20 && ep[2].armed && transfer(2, serial, 64)) ++packets;
    bool blocked = packets > 1 && !ep[2].armed && ep[0x82].armed && hid(7, 1, 0, 0, 64, 0, 0);
    bool recovery = configure() && transfer(2, serial, 1) && hid(8, 1, 0, 0, 64, 0, 0) &&
                    transfer(0x82, serial, 1);
    printf("mounted=%d cdc=%d hid=%d blocked=%d recovery=%d\n",
           mounted, cdc, reports, blocked, recovery);
    return !(mounted && cdc && reports && blocked && recovery);
}
