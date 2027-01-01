#if !defined(COMMS_H)
#define COMMS_H 1

#include <stdint.h>
#include <stdlib.h>

#include "hardware/sync.h"

template <uint32_t N>
struct FIFO
{
    uint32_t head;
    uint32_t tail;
    uint8_t data[N];

    FIFO()
    {
        head = tail = 0;
    }

    void clear()
    {
        tail = head;
    }

    uint32_t count() const
    {
        return head - tail;
    }

    bool is_full() const
    {
        return count() == N;
    }

    bool is_empty() const
    {
        return count() == 0;
    }

    void push(uint8_t v)
    {
        data[head % N] = v;
        __dmb();
        head++;
    }

    uint8_t pop()
    {
        uint8_t v = data[tail % N];
        __dmb();
        tail++;
        return v;
    }

    uint8_t peek()
    {
        return data[tail % N];
    }
};

void comms_begin_session(uint32_t addr, uint8_t *rom_base);
void comms_end_session();

// Takes the payload of a CommsData packet. Call from the packet handler: if the program has no room for
// all of it then the host is held back until it does. Never blocks.
void comms_receive(const uint8_t *data, uint32_t len);

// Moves data in both directions. Call from the main loop. Never blocks.
void comms_update();

#endif // COMMS_H
