#ifndef JP11_BRIDGE_H
#define JP11_BRIDGE_H

enum { BRIDGE_CAPACITY = 512 };

typedef struct {
    unsigned char fifo[BRIDGE_CAPACITY];
    unsigned head, count;
    unsigned baud, even;
    unsigned rx, errors, overruns, dropped;
} Bridge;

void bridge_init(Bridge *b);
void bridge_receive(Bridge *b, unsigned char lsr, unsigned char byte);
int bridge_pop(Bridge *b); /* -1 when empty, otherwise 0..255 */
int bridge_command(Bridge *b, unsigned char command);
void bridge_status(Bridge *b, int lse_ok);

#endif
