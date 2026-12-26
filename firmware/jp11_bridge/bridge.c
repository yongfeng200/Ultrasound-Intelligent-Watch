#include "bridge.h"

/* State belongs to one polling loop. No reliance on zero-filled RAM at reset. */
void bridge_init(Bridge *b)
{
    b->head = b->count = 0;
    b->rx = b->errors = b->overruns = b->dropped = 0;
    b->baud = 9600;
    b->even = 0;
}

static void push(Bridge *b, unsigned char value)
{
    b->fifo[(b->head + b->count) % BRIDGE_CAPACITY] = value;
    ++b->count;
}

void bridge_receive(Bridge *b, unsigned char lsr, unsigned char byte)
{
    /* LS1D100 MBUS LSR is read-to-clear. Count observations, not lost bytes. */
    if (lsr & 0x1c) ++b->errors;   /* break, frame or parity */
    if (lsr & 0x02) ++b->overruns;
    if (!(lsr & 0x01)) return;
    ++b->rx;
    if (b->count == BRIDGE_CAPACITY) {
        ++b->dropped;
        return;
    }
    push(b, byte);
}

int bridge_pop(Bridge *b)
{
    if (!b->count) return -1;
    int value = b->fifo[b->head];
    b->head = (b->head + 1) % BRIDGE_CAPACITY;
    --b->count;
    return value;
}

/* PC-only commands. Never interpret bytes received on the meter port. */
int bridge_command(Bridge *b, unsigned char command)
{
    unsigned baud = b->baud, even = b->even;
    switch (command) {
    case '1': baud = 1200; break;
    case '2': baud = 2400; break;
    case '4': baud = 4800; break;
    case '9': baud = 9600; break;
    case 'H': baud = 115200; break;
    case 'E': even = 1; break;
    case 'N': even = 0; break;
    default: return 0;
    }
    if (baud == b->baud && even == b->even) return 0;
    b->baud = baud;
    b->even = even;
    return 1;
}

static char *text(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    return p;
}

static char *number(char *p, unsigned value)
{
    char digits[10]; /* unsigned is 32 bits on LS1D100 */
    unsigned n = 0;
    do {
        digits[n++] = (char)('0' + value % 10);
        value /= 10;
    } while (value);
    while (n) *p++ = digits[--n];
    return p;
}

void bridge_status(Bridge *b, int lse_ok)
{
    /* Space for the literals plus five 10-digit values. Queue all or nothing. */
    char line[112];
    char *p = text(line, "\r\nJP11 baud=");
    p = number(p, b->baud);
    p = text(p, b->even ? " 8E1" : " 8N1");
    p = number(text(p, " rx="), b->rx);
    p = number(text(p, " err="), b->errors);
    p = number(text(p, " overrun="), b->overruns);
    p = number(text(p, " drop="), b->dropped);
    p = text(p, lse_ok ? " lse=1\r\n" : " lse=0\r\n");
    if (BRIDGE_CAPACITY - b->count < (unsigned)(p - line)) return;
    for (char *s = line; s < p; ++s) push(b, (unsigned char)*s);
}
