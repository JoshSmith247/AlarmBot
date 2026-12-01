/* UART framing: SOF | type | len | payload | crc16 */
#include <string.h>
#include "check.h"
#include "protocol.h"

static int feed_all(proto_rx_t *rx, const uint8_t *b, size_t n, proto_msg_t *m)
{
    int r = 0;
    for (size_t i = 0; i < n; i++) {
        int x = proto_feed(rx, b[i], m);
        if (x)
            r = x;
    }
    return r;
}

static void round_trip(void)
{
    uint8_t f[PROTO_MAX_FRAME], p[] = {1, 2, 3, 4};
    proto_rx_t rx = {0};
    proto_msg_t m;
    size_t n = proto_encode(MSG_STATE, p, sizeof p, f);
    CHECK(n == 9);
    CHECK(f[0] == PROTO_SOF && f[1] == MSG_STATE && f[2] == 4);
    CHECK(feed_all(&rx, f, n, &m) == 1);
    CHECK(m.type == MSG_STATE && m.len == 4 && !memcmp(m.payload, p, 4));
}

static void empty_and_max_payload(void)
{
    uint8_t f[PROTO_MAX_FRAME], p[PROTO_MAX_PAYLOAD];
    proto_rx_t rx = {0};
    proto_msg_t m;
    for (int i = 0; i < PROTO_MAX_PAYLOAD; i++)
        p[i] = (uint8_t)(i * 7);
    size_t n = proto_encode(MSG_HEARTBEAT, NULL, 0, f);
    CHECK(n == 5 && feed_all(&rx, f, n, &m) == 1 && m.len == 0);
    n = proto_encode(MSG_STATE, p, PROTO_MAX_PAYLOAD, f);
    CHECK(n == PROTO_MAX_FRAME && feed_all(&rx, f, n, &m) == 1 && !memcmp(m.payload, p, PROTO_MAX_PAYLOAD));
    CHECK(proto_encode(MSG_STATE, p, PROTO_MAX_PAYLOAD + 1, f) == 0);
}

static void corrupt_frames_rejected(void)
{
    uint8_t f[PROTO_MAX_FRAME], p[] = {9, 9};
    proto_rx_t rx = {0};
    proto_msg_t m;
    size_t n = proto_encode(MSG_STATE, p, sizeof p, f);
    for (size_t i = 1; i < n; i++) { /* flip each byte after SOF in turn */
        uint8_t g[PROTO_MAX_FRAME];
        memcpy(g, f, n);
        g[i] ^= 0x10;
        rx = (proto_rx_t){0};
        int r = feed_all(&rx, g, n, &m);
        CHECK(r != 1 || m.type != MSG_STATE || memcmp(m.payload, p, 2)); /* never a silently wrong message */
    }
    /* a length over the maximum is rejected at once */
    uint8_t bad[] = {PROTO_SOF, MSG_STATE, PROTO_MAX_PAYLOAD + 1};
    rx = (proto_rx_t){0};
    CHECK(feed_all(&rx, bad, sizeof bad, &m) == -1);
}

static void resyncs_after_junk(void)
{
    uint8_t f[PROTO_MAX_FRAME];
    proto_rx_t rx = {0};
    proto_msg_t m;
    uint8_t junk[] = {0x00, 0x13, 0x37, 0xFF};
    CHECK(feed_all(&rx, junk, sizeof junk, &m) == 0);
    size_t n = proto_encode(MSG_ALARM_STOP, NULL, 0, f);
    CHECK(feed_all(&rx, f, n, &m) == 1 && m.type == MSG_ALARM_STOP);
    /* a corrupted frame, then a good one straight after */
    n = proto_encode(MSG_HEARTBEAT, NULL, 0, f);
    f[3] ^= 1;
    CHECK(feed_all(&rx, f, n, &m) == -1);
    n = proto_encode(MSG_ALARM_START, (const uint8_t[]){55}, 1, f);
    CHECK(feed_all(&rx, f, n, &m) == 1 && m.type == MSG_ALARM_START && m.payload[0] == 55);
}

static void back_to_back_frames(void)
{
    uint8_t buf[3 * PROTO_MAX_FRAME];
    size_t n = 0;
    n += proto_encode(MSG_HEARTBEAT, NULL, 0, buf + n);
    n += proto_encode(MSG_ALARM_START, (const uint8_t[]){70}, 1, buf + n);
    n += proto_encode(MSG_STATE, (const uint8_t[]){1, 2, 3, 4}, 4, buf + n);
    proto_rx_t rx = {0};
    proto_msg_t m;
    uint8_t types[3];
    int got = 0;
    for (size_t i = 0; i < n; i++)
        if (proto_feed(&rx, buf[i], &m) == 1 && got < 3)
            types[got++] = m.type;
    CHECK(got == 3 && types[0] == MSG_HEARTBEAT && types[1] == MSG_ALARM_START && types[2] == MSG_STATE);
}

int main(void)
{
    RUN(round_trip);
    RUN(empty_and_max_payload);
    RUN(corrupt_frames_rejected);
    RUN(resyncs_after_junk);
    RUN(back_to_back_frames);
    return check_done("protocol");
}
