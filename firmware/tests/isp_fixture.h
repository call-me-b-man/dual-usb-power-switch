/* Included by usb_sim.c to share the simulated endpoints and board. */
static void advance(unsigned ms)
{
    while (ms--) {
        ++tick;
        poll();
    }
    fprintf(stderr, "t=%u power=%u disconnects=%u entries=%u fault=%u\n",
            tick, state, disconnects, entries, fault);
}

static bool idle(void)
{
    advance(100);
    return state == 1 && !disconnects && !entries && !fault;
}

static bool send_isp(uint8_t seq, unsigned len, unsigned corrupt)
{
    uint8_t req[64] = {0xA5, 1, seq, 0x7F, 'I', 'S', 'P', '!'};
    if (corrupt < sizeof(req)) req[corrupt] ^= 1;
    fprintf(stderr, "OUT seq=%u len=%u flip=%u (64=none)\n", seq, len, corrupt);
    return transfer(3, req, len);
}

static bool query(uint8_t seq)
{
    uint8_t req[64] = {0xA5, 1, seq, 1};
    return transfer(3, req, sizeof(req));
}

static bool response(uint8_t seq, uint8_t cmd, uint8_t status, uint8_t rejected, bool ack)
{
    uint8_t expected[64] = {0x5A, 1, seq, cmd, status, 1, 1, [16] = rejected, [21] = 1};
    endpoint_t *in = &ep[0x83];
    fprintf(stderr, "IN t=%u seq=%u ack=%u data=", tick, seq, ack);
    if (in->armed && in->buf && in->size == 64) {
        for (unsigned i = 0; i < 64; ++i) fprintf(stderr, "%02x", in->buf[i]);
    }
    fputc('\n', stderr);
    return in->armed && in->buf && in->size == 64 && !memcmp(in->buf, expected, 64) &&
           (!ack || transfer(0x83, expected, 64));
}

static bool malformed(uint8_t seq, unsigned len, unsigned corrupt)
{
    return send_isp(seq, len, corrupt) && response(seq, 0x7F, 1, 0, true) && idle();
}

static bool saturated(void)
{
    for (unsigned i = 20; i < 25; ++i) if (!query(i)) return false;
    if (!send_isp(25, 64, 64) || !idle()) return false;
    for (unsigned i = 20; i < 25; ++i) {
        if (!response(i, 1, 0, 0, true) || !idle()) return false;
    }
    return !ep[0x83].armed && query(26) && response(26, 1, 0, 1, true) && idle();
}
static bool control_out(const uint8_t *payload, unsigned n)
{
    const uint8_t setup[8] = {0x21, 9, 0, 2, 2, 0, 64, 0};
    dcd_event_setup_received(0, setup, true);
    poll();
    if (!transfer(0, payload, n)) return false;
    fprintf(stderr, "SET_REPORT declared=64 actual=%u status_in=%d hid_in=%d\n",
            n, ep[0x80].armed, ep[0x83].armed);
    return true;
}

static bool truncated_control(void)
{
    /* Stale suffix would turn the four-byte prefix into a valid upgrade. */
    uint8_t seed[64] = {0, 1, 40, 0x7F, 'I', 'S', 'P', '!'};
    uint8_t prefix[4] = {0xA5, 1, 41, 0x7F};
    uint8_t status[64] = {0xA5, 1, 42, 1};
    return control_out(seed, 64) && transfer(0x80, NULL, 0) &&
           response(40, 0x7F, 1, 0, true) && control_out(prefix, 4) && idle() &&
           !ep[0x80].armed && !ep[0x83].armed && control_out(status, 64) &&
           transfer(0x80, NULL, 0) && response(42, 1, 0, 0, true) && idle();
}

static int exercise_isp(void)
{
    if (!composite_init() || !configure() || !hid(1, 2, 1, 1, 64, 0, 1)) {
        fprintf(stderr, "ISP setup failed\n");
        return 2;
    }
    bool brief = malformed(2, 63, 64) && truncated_control();
    bool magic = true;
    for (unsigned i = 4; i <= 7; ++i) magic &= malformed(i, 64, i);
    bool tail = malformed(8, 64, 8) && malformed(9, 64, 63);
    bool pending = send_isp(10, 64, 64) && response(10, 0x7F, 0, 0, false) && idle();
    dcd_edpt_close_all(0);
    dcd_event_bus_reset(0, TUSB_SPEED_FULL, true);
    poll();
    bool reset = pending && !tud_mounted() && idle() && set_configuration() &&
                 query(11) && response(11, 1, 0, 0, true) && idle();
    bool full = saturated();
    bool prior = query(30) && send_isp(31, 64, 64) && idle() &&
                 response(30, 1, 0, 1, true) && idle();
    bool reply = prior && response(31, 0x7F, 0, 1, false) && idle() &&
                 response(31, 0x7F, 0, 1, true);
    bool off = reply && !state && disconnects == 1 && !fault;
    advance(49);
    bool delay = off && !entries;
    advance(51);
    delay &= entries == 1 && entered_at - disconnected_at >= 50 &&
             entered_at - disconnected_at <= 100;
    bool once = entries == 1;
    advance(1000);
    once &= entries == 1 && disconnects == 1 && !fault;
    off &= !unsafe_entry && !state;
    printf("short=%d magic=%d tail=%d full=%d prior=%d reset=%d reply=%d off=%d delay=%d once=%d\n",
           brief, magic, tail, full, prior, reset, reply, off, delay, once);
    return 0;
}
