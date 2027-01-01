#include <stdarg.h>

#include "debug_link.h"

// The output is written in parts. If the host reconnects part way through then the new session should
// not get the rest of it.
static uint16_t printf_session;

static void put(const char *str, uint8_t len)
{
    if (debug_link_update() && debug_link_session() == printf_session)
    {
        debug_link_write(str, len);
    }
}

static void put_char(char c)
{
    put(&c, 1);
}

static void put_padded(const char *str, uint8_t len, uint8_t width, char pad)
{
    while (width > len)
    {
        put_char(pad);
        width--;
    }
    put(str, len);
}

// Returns value / base and sets remainder. The compiler's library is not used because it is not always
// for the right CPU, the one of m68k-linux-gnu-gcc has 68020 instructions for example.
static unsigned long divide(unsigned long value, uint8_t base, uint8_t *remainder)
{
    uint8_t r = 0;
    for (uint8_t i = 0; i < 32; i++)
    {
        r <<= 1;
        if (value & 0x80000000) r |= 1;
        value <<= 1;
        if (r >= base)
        {
            r -= base;
            value |= 1;
        }
    }
    *remainder = r;
    return value;
}

static void put_number(unsigned long value, uint8_t base, bool negative, uint8_t width, char pad)
{
    char digits[11]; // 32 bits in decimal, and a sign
    uint8_t pos = sizeof(digits);

    do
    {
        uint8_t digit;
        value = divide(value, base, &digit);
        digits[--pos] = digit < 10 ? '0' + digit : 'a' + digit - 10;
    } while (value != 0);

    if (negative)
    {
        if (pad == '0')
        {
            put_char('-');
            if (width > 0) width--;
        }
        else
        {
            digits[--pos] = '-';
        }
    }

    put_padded(digits + pos, sizeof(digits) - pos, width, pad);
}

void debug_link_printf(const char *fmt, ...)
{
    va_list args;
    va_start(args, fmt);

    debug_link_update();
    printf_session = debug_link_session();

    for (; *fmt != 0; fmt++)
    {
        if (*fmt != '%')
        {
            put_char(*fmt);
            continue;
        }
        fmt++;

        char pad = ' ';
        uint8_t width = 0;
        bool is_long = false;

        if (*fmt == '0') pad = '0';
        while (*fmt >= '0' && *fmt <= '9')
        {
            width = width * 10 + (*fmt++ - '0');
        }
        if (*fmt == 'l')
        {
            is_long = true;
            fmt++;
        }

        switch (*fmt)
        {
        case 'd':
        {
            const long value = is_long ? va_arg(args, long) : va_arg(args, int);
            put_number(value < 0 ? 0 - (unsigned long)value : (unsigned long)value, 10, value < 0, width, pad);
            break;
        }
        case 'u':
        case 'x':
        {
            const unsigned long value = is_long ? va_arg(args, unsigned long) : va_arg(args, unsigned int);
            put_number(value, *fmt == 'x' ? 16 : 10, false, width, pad);
            break;
        }
        case 'c':
            put_char((char)va_arg(args, int));
            break;
        case 's':
        {
            const char *str = va_arg(args, const char *);
            uint8_t len = 0;
            while (str[len] != 0 && len < 255) len++;
            put_padded(str, len, width, ' ');
            break;
        }
        case 0:
            va_end(args);
            return;
        default: // including %%
            put_char(*fmt);
            break;
        }
    }

    va_end(args);
}
