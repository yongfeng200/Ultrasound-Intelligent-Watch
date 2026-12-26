#include "bridge.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); \
        exit(EXIT_FAILURE); \
    } \
} while (0)

enum { CAPACITY = 512 };

static void test_receive(void)
{
    Bridge b;
    memset(&b, 0xa5, sizeof b);
    bridge_init(&b);
    CHECK(b.baud == 9600 && b.even == 0);
    CHECK(b.rx == 0 && b.errors == 0 && b.overruns == 0 && b.dropped == 0);
    CHECK(bridge_pop(&b) == -1);

    bridge_receive(&b, 0x00, 0xaa);
    bridge_receive(&b, 0x1e, 0xbb); /* Multiple errors, no data ready. */
    CHECK(b.rx == 0 && b.errors == 1 && b.overruns == 1);
    CHECK(bridge_pop(&b) == -1);

    bridge_receive(&b, 0x05, 0x00);
    bridge_receive(&b, 0x09, 0xff);
    bridge_receive(&b, 0x11, '?');
    bridge_receive(&b, 0x03, 'H');
    CHECK(b.rx == 4 && b.errors == 4 && b.overruns == 2);
    CHECK(bridge_pop(&b) == 0 && bridge_pop(&b) == 255);
    CHECK(bridge_pop(&b) == '?' && bridge_pop(&b) == 'H');
    CHECK(bridge_pop(&b) == -1 && b.baud == 9600);
}

static void test_fifo(void)
{
    Bridge b;
    int i;
    bridge_init(&b);
    for (i = 0; i < CAPACITY; ++i)
        bridge_receive(&b, 1, (unsigned char)i);
    CHECK(b.dropped == 0);
    bridge_receive(&b, 1, 0x55);
    CHECK(b.dropped == 1);

    /* Free an uneven prefix, then wrap the write position and fill again. */
    for (i = 0; i < 137; ++i)
        CHECK(bridge_pop(&b) == (i & 255));
    for (i = 0; i < 137; ++i)
        bridge_receive(&b, 1, (unsigned char)(255 - i));
    bridge_receive(&b, 1, 0x66);
    CHECK(b.dropped == 2 && b.overruns == 0);
    for (i = 137; i < CAPACITY; ++i)
        CHECK(bridge_pop(&b) == (i & 255));
    for (i = 0; i < 137; ++i)
        CHECK(bridge_pop(&b) == 255 - i);
    CHECK(bridge_pop(&b) == -1);
}

static void test_commands(void)
{
    static const struct {
        unsigned char cmd;
        int changed;
        unsigned int baud;
        unsigned even;
    } cases[] = {
        {'9', 0, 9600, 0}, {'N', 0, 9600, 0}, {'1', 1, 1200, 0},
        {'E', 1, 1200, 1}, {'E', 0, 1200, 1}, {'2', 1, 2400, 1},
        {'4', 1, 4800, 1}, {'9', 1, 9600, 1}, {'H', 1, 115200, 1},
        {'H', 0, 115200, 1}, {'!', 0, 115200, 1}, {'N', 1, 115200, 0}
    };
    Bridge b;
    size_t i;
    bridge_init(&b);
    bridge_receive(&b, 1, 0xa5);
    for (i = 0; i < sizeof cases / sizeof cases[0]; ++i) {
        CHECK(bridge_command(&b, cases[i].cmd) == cases[i].changed);
        CHECK(b.baud == cases[i].baud && b.even == cases[i].even);
    }
    CHECK(bridge_pop(&b) == 0xa5 && bridge_pop(&b) == -1);
}

static int read_status(Bridge *b, int lse_ok, char *line)
{
    int ch, len = 0;
    bridge_status(b, lse_ok);
    while ((ch = bridge_pop(b)) != -1) {
        CHECK(len < CAPACITY && ch > 0 && ch < 128);
        line[len++] = (char)ch;
    }
    line[len] = '\0';
    CHECK(len >= 2 && strcmp(line + len - 2, "\r\n") == 0);
    return len;
}

static void test_status(void)
{
    Bridge b;
    char line[CAPACITY + 1];
    int i, len, shortage;
    bridge_init(&b);
    bridge_receive(&b, 0x0b, 0x80);
    CHECK(bridge_pop(&b) == 0x80);
    read_status(&b, 1, line);
    CHECK(strstr(line, "JP11") && strstr(line, "baud=9600"));
    CHECK(strstr(line, "rx=1") && strstr(line, "err=1"));
    CHECK(strstr(line, "overrun=1") && strstr(line, "drop=0"));
    CHECK(strstr(line, "lse=1"));

    /* Keep counters identical while varying free space by exactly one byte. */
    bridge_init(&b);
    for (i = 0; i < CAPACITY; ++i) {
        bridge_receive(&b, 1, (unsigned char)i);
        CHECK(bridge_pop(&b) == (i & 255));
    }
    len = read_status(&b, 0, line);
    CHECK(strstr(line, "lse=0") && strstr(line, "rx=512"));

    for (shortage = 0; shortage <= 1; ++shortage) {
        bridge_init(&b);
        for (i = 0; i < CAPACITY; ++i)
            bridge_receive(&b, 1, (unsigned char)i);
        for (i = 0; i < len - shortage; ++i)
            CHECK(bridge_pop(&b) == (i & 255));
        bridge_status(&b, 0);
        for (i = len - shortage; i < CAPACITY; ++i)
            CHECK(bridge_pop(&b) == (i & 255));
        if (!shortage) {
            for (i = 0; i < len; ++i)
                CHECK(bridge_pop(&b) == line[i]);
        }
        CHECK(bridge_pop(&b) == -1);
    }
}

int main(void)
{
    test_receive();
    test_fifo();
    test_commands();
    test_status();
    puts("jp11 bridge tests passed");
    return 0;
}
