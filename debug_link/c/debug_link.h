#if !defined(DEBUG_LINK_H)
#define DEBUG_LINK_H 1

#include <stdbool.h>
#include <stdint.h>

// Debug link: a byte stream between the program and a host PC, through a PicoROM in one of the CPU's
// ROM sockets. See ../README.md for how to use this and ../PROTOCOL.md for how it works.

// ---- Configuration, define these on the command line of the compiler ----
//
// DEBUG_LINK_ADDR      CPU address of the registers, which has to be in ROM space.
// DEBUG_LINK_STRIDE    Distance between two bytes of the same PicoROM. 1 for an 8-bit bus and 2 for a
//                      16-bit bus that has an 8-bit ROM for each half.
// DEBUG_LINK_IDLE()    Optional, called repeatedly by the functions that wait. This is the place to
//                      reset a watchdog.
//
// For a CPU where that is not enough to make a pointer, such as the 8086, define this instead of
// DEBUG_LINK_ADDR:
// DEBUG_LINK_READ(offset)  Read the byte at this offset in the PicoROM's registers. It has to be a
//                          single volatile byte read.

#if !defined(DEBUG_LINK_STRIDE)
#define DEBUG_LINK_STRIDE 1
#endif

#if !defined(DEBUG_LINK_READ)
#define DEBUG_LINK_READ(offset) \
    (*(const volatile uint8_t *)((DEBUG_LINK_ADDR) + (uint16_t)(offset) * DEBUG_LINK_STRIDE))
#endif

#if !defined(DEBUG_LINK_IDLE)
#define DEBUG_LINK_IDLE() ((void)0)
#endif

// Sizes have to be a power of 2
#if !defined(DEBUG_LINK_IN_FIFO_SIZE)
#define DEBUG_LINK_IN_FIFO_SIZE 64
#endif

#if !defined(DEBUG_LINK_OUT_FIFO_SIZE)
#define DEBUG_LINK_OUT_FIFO_SIZE 256
#endif

// ---- Interface ----

#define DEBUG_LINK_EOF (-1)

// Moves data between the FIFOs and the host, returns true if the link is active. This never
// blocks. Output only leaves the FIFO when this or one of the functions below is called, so call it
// from the main loop. None of these functions can be called from an interrupt.
bool debug_link_update(void);

// Whether the host is connected
bool debug_link_check_active(void);

// Changes every time that the host connects, which also empties both FIFOs
uint16_t debug_link_session(void);

// Number of bytes that can be read without blocking. Call this before reading the start of a message
// to also accept a new session, see below.
int debug_link_available(void);

// These block, but only while the link is active.
//
// If it is not active then whatever was received before the host disconnected can still be read,
// and nothing can be written. They also return early if the host disconnects or reconnects
// part way through.
//
// The first read after the host has connected returns nothing, unless debug_link_available was
// called first. So a message that is read in parts can't have parts from two sessions.

// Returns DEBUG_LINK_EOF if the link is not active and there is nothing to read, or at the start of a
// new session
int debug_link_getc(void);

// Returns c, or DEBUG_LINK_EOF if it could not be written
int debug_link_putc(int c);

// Waits for len bytes, returns the number of bytes read
int debug_link_read(void *buffer, int len);

// Returns the number of bytes written. This only waits for there to be space in the FIFO, use
// debug_link_flush to wait for the data to be sent.
int debug_link_write(const void *data, int len);

// Writes a string, without adding a newline. Returns the number of bytes written.
int debug_link_puts(const char *str);

// Reads a line and returns its length. The \n or \r\n at the end is removed and a zero is added.
// If the line does not fit in size then the rest of it is returned by the next call. Returns
// DEBUG_LINK_EOF if the host disconnects or reconnects before the end of the line.
int debug_link_readline(char *str, int size);

// Waits for the out FIFO to be empty, returns false if the link is not active
bool debug_link_flush(void);

// A small printf, in debug_link_printf.c. It supports %d %u %x %c %s %%, an l modifier, and a width
// that can start with 0.
void debug_link_printf(const char *fmt, ...);

#endif // DEBUG_LINK_H
