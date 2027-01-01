// Debug link, see debug_link.h for the interface.
//
// This was written for the test ROMs of the Taito Z MiSTer core. It only needs a C99 compiler and
// about 20 bytes of RAM on top of the FIFOs, and all of its variables start as 0.

#include <stddef.h>

#include "debug_link.h"

// Offsets in the PicoROM of the registers, see ../PROTOCOL.md. They are 32 bits but only the least
// significant byte is used.
#define REG_MAGIC   0x000
#define REG_ACTIVE  0x004
#define REG_PENDING 0x008
#define REG_IN_SEQ  0x00c
#define REG_OUT_SEQ 0x010
#define REG_IN_BYTE 0x200   // reading this takes the byte
#define REG_OUT     0x300   // reading REG_OUT + b sends b

// The PicoROM needs a few microseconds to acknowledge a byte or put up the next one. This is the
// number of times that debug_link_update will check before it gives up until the next call.
#define UPDATE_POLLS 16

#define IS_FIFO_SIZE(x) ((x) > 0 && (x) <= 0x8000 && ((x) & ((x) - 1)) == 0)
_Static_assert(IS_FIFO_SIZE(DEBUG_LINK_IN_FIFO_SIZE), "DEBUG_LINK_IN_FIFO_SIZE is not a power of 2");
_Static_assert(IS_FIFO_SIZE(DEBUG_LINK_OUT_FIFO_SIZE), "DEBUG_LINK_OUT_FIFO_SIZE is not a power of 2");

// The counts are not wrapped to the size of the FIFO, so the difference is the number of bytes
static uint8_t in_fifo[DEBUG_LINK_IN_FIFO_SIZE];
static uint16_t in_head;
static uint16_t in_tail;

static uint8_t out_fifo[DEBUG_LINK_OUT_FIFO_SIZE];
static uint16_t out_head;
static uint16_t out_tail;

static bool magic_valid;
static bool link_active;
static uint16_t session_count;
static uint16_t read_session;    // the session that the program is reading from

static uint8_t in_seq;          // bytes taken from the PicoROM
static uint8_t out_seq;         // bytes given to the PicoROM
static bool out_unacked;        // it has not acknowledged the last one

static uint16_t in_count(void)
{
    return in_head - in_tail;
}

static uint16_t out_count(void)
{
    return out_head - out_tail;
}

bool debug_link_check_active(void)
{
    if (DEBUG_LINK_READ(REG_ACTIVE) != 1) return false;

    if (!magic_valid)
    {
        magic_valid = DEBUG_LINK_READ(REG_MAGIC + 0) == 'P' && DEBUG_LINK_READ(REG_MAGIC + 1) == 'I' &&
                      DEBUG_LINK_READ(REG_MAGIC + 2) == 'C' && DEBUG_LINK_READ(REG_MAGIC + 3) == 'O';
    }

    return magic_valid;
}

// The PicoROM only puts up the next byte after the last one has been taken, so this is 0 or 1
// unless the host has started a new session.
static uint8_t in_waiting(void)
{
    return DEBUG_LINK_READ(REG_IN_SEQ) - in_seq;
}

static bool out_ready(void)
{
    if (out_unacked && DEBUG_LINK_READ(REG_OUT_SEQ) == out_seq)
    {
        out_unacked = false;
    }
    return !out_unacked;
}

// Sessions do not have an ID. If the host reconnects without active being seen to go low then it is
// the PicoROM's counts starting again from 0 that shows it. They are only 8 bits, so this is missed
// if our counts happen to match, such as when a multiple of 256 bytes has been sent.
//
// The PicoROM can change a count while the CPU is reading it, which then gets a mix of the old and
// new value. So it is only a new session if the counts are still wrong when they are read again.
static bool counts_valid(void)
{
    for (int i = 0; i < 4; i++)
    {
        const uint8_t unacked = out_seq - DEBUG_LINK_READ(REG_OUT_SEQ);
        if (unacked <= (out_unacked ? 1 : 0) && in_waiting() <= 1) return true;
    }
    return false;
}

static bool update_session(void)
{
    if (debug_link_check_active())
    {
        if (link_active && counts_valid()) return true;

        // The PicoROM clears active before it resets the counts and sets it when it is ready, so
        // it has to be checked again after seeing the counts change.
        if (debug_link_check_active())
        {
            link_active = true;
            in_seq = 0;
            out_seq = 0;
            out_unacked = false;
            in_tail = in_head;
            out_tail = out_head;
            session_count++;
            return true;
        }
    }

    link_active = false;
    return false;
}

bool debug_link_update(void)
{
    if (!update_session()) return false;

    int polls = 0;
    while (polls < UPDATE_POLLS)
    {
        bool progress = false;
        bool wait = false;

        if (in_count() < DEBUG_LINK_IN_FIFO_SIZE)
        {
            const uint8_t waiting = in_waiting();
            if (waiting > 1) break; // new session

            if (waiting == 1)
            {
                in_fifo[in_head % DEBUG_LINK_IN_FIFO_SIZE] = DEBUG_LINK_READ(REG_IN_BYTE);
                in_head++;
                in_seq++;
                progress = true;
            }
            else if (DEBUG_LINK_READ(REG_PENDING))
            {
                wait = true;
            }
        }

        if (out_count() > 0)
        {
            if (out_ready())
            {
                (void)DEBUG_LINK_READ(REG_OUT + out_fifo[out_tail % DEBUG_LINK_OUT_FIFO_SIZE]);
                out_tail++;
                out_seq++;
                out_unacked = true;
                progress = true;
            }
            else
            {
                wait = true;
            }
        }

        if (progress)
        {
            polls = 0;
        }
        else if (wait)
        {
            polls++;
        }
        else
        {
            break;
        }
    }

    return true;
}

uint16_t debug_link_session(void)
{
    return session_count;
}

int debug_link_available(void)
{
    debug_link_update();
    read_session = session_count;
    return in_count();
}

int debug_link_read(void *buffer, int len)
{
    uint8_t *buffer8 = (uint8_t *)buffer;
    int count = 0;

    while (count < len)
    {
        DEBUG_LINK_IDLE();
        const bool active = debug_link_update();

        if (read_session != session_count)
        {
            read_session = session_count;
            break;
        }

        if (in_count() == 0 && !active) break;

        while (count < len && in_count() > 0)
        {
            buffer8[count] = in_fifo[in_tail % DEBUG_LINK_IN_FIFO_SIZE];
            in_tail++;
            count++;
        }
    }

    return count;
}

int debug_link_write(const void *data, int len)
{
    const uint8_t *data8 = (const uint8_t *)data;
    int count = 0;

    if (!debug_link_update()) return 0;
    const uint16_t session = session_count;

    while (count < len)
    {
        if (out_count() < DEBUG_LINK_OUT_FIFO_SIZE)
        {
            out_fifo[out_head % DEBUG_LINK_OUT_FIFO_SIZE] = data8[count];
            out_head++;
            count++;
            continue;
        }

        DEBUG_LINK_IDLE();
        if (!debug_link_update() || session != session_count) break;
    }

    return count;
}

int debug_link_getc(void)
{
    uint8_t c;
    return debug_link_read(&c, 1) == 1 ? c : DEBUG_LINK_EOF;
}

int debug_link_putc(int c)
{
    const uint8_t c8 = c;
    return debug_link_write(&c8, 1) == 1 ? c8 : DEBUG_LINK_EOF;
}

int debug_link_puts(const char *str)
{
    int len = 0;
    while (str[len] != 0) len++;
    return debug_link_write(str, len);
}

int debug_link_readline(char *str, int size)
{
    int len = 0;

    if (size < 1) return DEBUG_LINK_EOF;

    while (len < size - 1)
    {
        const int c = debug_link_getc();

        if (c == DEBUG_LINK_EOF)
        {
            str[0] = 0;
            return DEBUG_LINK_EOF;
        }

        if (c == '\n')
        {
            if (len > 0 && str[len - 1] == '\r') len--;
            break;
        }

        str[len] = c;
        len++;
    }

    str[len] = 0;
    return len;
}

bool debug_link_flush(void)
{
    if (!debug_link_update()) return false;
    const uint16_t session = session_count;

    while (out_count() > 0 || !out_ready())
    {
        DEBUG_LINK_IDLE();
        if (!debug_link_update() || session != session_count) return false;
    }

    return true;
}
