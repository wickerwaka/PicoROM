// A command line for the host's terminal, over the debug link. This is the same for every CPU.

#include "debug_link.h"

static const char *skip_spaces(const char *s)
{
    while (*s == ' ') s++;
    return s;
}

// If the line starts with this command then return what follows it, otherwise 0
static const char *match(const char *line, const char *name)
{
    while (*name)
    {
        if (*line++ != *name++) return 0;
    }
    if (*line != 0 && *line != ' ') return 0;
    return skip_spaces(line);
}

static const char *parse_number(const char *s, long *value)
{
    const bool negative = *s == '-';
    if (negative) s++;

    long result = 0;
    while (*s >= '0' && *s <= '9')
    {
        result = result * 10 + (*s++ - '0');
    }
    *value = negative ? -result : result;
    return skip_spaces(s);
}

static void run_command(const char *line)
{
    const char *args;

    if ((args = match(line, "hello")) != 0)
    {
        debug_link_printf("Hello %s!\n", *args ? args : "world");
    }
    else if ((args = match(line, "add")) != 0)
    {
        long a, b;
        args = parse_number(args, &a);
        parse_number(args, &b);
        debug_link_printf("%ld + %ld = %ld (0x%08lx)\n", a, b, a + b, (unsigned long)(a + b));
    }
    else if (match(line, "help"))
    {
        debug_link_puts("hello NAME\nadd A B\nhelp\n");
    }
    else if (*line != 0)
    {
        debug_link_printf("Unknown command '%s', try 'help'\n", line);
    }
}

int main(void)
{
    static char line[64];
    uint16_t session = 0;

    while (true)
    {
        // The rest of the program's main loop would go here. It is not held up by the link, as long
        // as the host sends whole lines.

        DEBUG_LINK_IDLE();
        const int available = debug_link_available();

        if (session != debug_link_session())
        {
            session = debug_link_session();
            debug_link_puts("PicoROM debug link example\n> ");
        }

        if (available > 0 && debug_link_readline(line, sizeof(line)) != DEBUG_LINK_EOF)
        {
            run_command(line);
            if (session == debug_link_session()) debug_link_puts("> ");
        }
    }
}
