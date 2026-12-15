#include <kern.h>
#include <io.h>
#include <smp.h>

_Noreturn void panic(const char *fmt, ...)
{
    va_list ap;

    cli();
    if (!panic_begin()) {
        for (;;)
            hlt();
    }
    smp_halt_others();
    kputs("\n*** KERNEL PANIC: ");
    va_start(ap, fmt);
    kvprintf(fmt, ap);
    va_end(ap);
    kputs("\nSystem halted.\n");
    for (;;)
        hlt();
}
