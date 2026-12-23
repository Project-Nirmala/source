#include <smp.h>
#include <proc.h>
#include <mm.h>
#include <kern.h>
#include <msr.h>
#include <blk.h>
#include <cmdline.h>
#include <limine_req.h>

#define AP_STACK_SIZE 16384

extern void ap_entry(struct limine_mp_info *info);

static volatile uint32_t bkl_word;
static volatile int      panicking;
static char              ncpu_blob[8];

void bkl_lock(void)
{
    while (__atomic_exchange_n(&bkl_word, 1, __ATOMIC_ACQUIRE))
        while (__atomic_load_n(&bkl_word, __ATOMIC_RELAXED))
            cpu_pause();
}

void bkl_unlock(void)
{
    __atomic_store_n(&bkl_word, 0, __ATOMIC_RELEASE);
}

/*
 * Frames raised by kernel code (exceptions, vector < 32, CS ring 0) are
 * nested inside an entry that already holds the lock. Everything else
 * (user mode, syscalls, interrupts arriving while idle) is an outermost
 * entry. Newly created processes start at isr_return with a user-mode
 * frame, so they release the lock the scheduler handed over to them.
 */
bool bkl_frame_needs_lock(const struct trapframe *tf)
{
    return !(tf->vector < 32 && !(tf->cs & 3));
}

void bkl_release_frame(const struct trapframe *tf)
{
    if (bkl_frame_needs_lock(tf))
        bkl_unlock();
}

bool panic_active(void)
{
    return __atomic_load_n(&panicking, __ATOMIC_ACQUIRE) != 0;
}

/* Returns true for the first caller, false if some CPU is already panicking. */
bool panic_begin(void)
{
    return !__atomic_exchange_n(&panicking, 1, __ATOMIC_ACQ_REL);
}

void smp_halt_others(void)
{
    if (ncpus > 1 && lapic_ready())
        lapic_nmi_others();
}

static void send_ipi(int vector, bool idle_only)
{
    struct cpu *me = this_cpu();
    int i;

    for (i = 0; i < ncpus; i++) {
        struct cpu *c = &cpus[i];

        if (c == me || !c->online)
            continue;
        if (idle_only && c->cur != c->idle)
            continue;
        lapic_ipi(c->lapic_id, vector);
    }
}

void smp_tick_others(void)
{
    if (ncpus > 1)
        send_ipi(VEC_TICK, false);
}

/* Something became runnable: nudge CPUs that are sitting in the idle loop. */
void smp_kick(void)
{
    if (ncpus > 1)
        send_ipi(VEC_RESCHED, true);
}

void ap_main(struct cpu *c)
{
    gdt_init_cpu(c->id);
    cpu_setup(c);           /* sets GS base: must follow gdt_init_cpu() */
    idt_load();
    fpu_init_cpu();
    lapic_init_ap();

    __atomic_store_n(&c->online, 1, __ATOMIC_RELEASE);
    for (;;) {
        sti();
        hlt();
    }
}

static int cmdline_int(const char *key, int def)
{
    char v[16];
    int n = 0, i;

    if (!cmdline_value(key, v, sizeof(v)))
        return def;
    for (i = 0; v[i] >= '0' && v[i] <= '9'; i++)
        n = n * 10 + (v[i] - '0');
    return i ? n : def;
}

static bool cmdline_flag(const char *flag)
{
    const char *p = cmdline_get();
    size_t fl = strlen(flag);

    while (*p) {
        const char *s;

        while (*p == ' ')
            p++;
        s = p;
        while (*p && *p != ' ')
            p++;
        if ((size_t)(p - s) == fl && !memcmp(s, flag, fl))
            return true;
    }
    return false;
}

static bool wait_online(struct cpu *c)
{
    uint64_t start = cpu_rdtsc();

    while (!__atomic_load_n(&c->online, __ATOMIC_ACQUIRE)) {
        if (cpu_rdtsc() - start > 8000000000UL)
            return false;
        cpu_pause();
    }
    return true;
}

void smp_init(void)
{
    struct limine_mp_response *r = mp_req.response;
    int max = cmdline_int("maxcpus", MAXCPU), started = 0;
    uint64_t i;

    cpus[0].lapic_id = lapic_ready() ? lapic_id() : 0;
    cpus[0].online = 1;

    if (cmdline_flag("nosmp") || max < 2) {
        kprintf("[ok] smp: disabled on the command line, 1 cpu\n");
    } else if (!r || !lapic_ready()) {
        kprintf("[ok] smp: not available, 1 cpu\n");
    } else {
        if (max > MAXCPU)
            max = MAXCPU;
        for (i = 0; i < r->cpu_count && ncpus < max; i++) {
            struct limine_mp_info *info = r->cpus[i];
            struct cpu *c = &cpus[ncpus];
            uint8_t *stack;

            if (info->lapic_id == r->bsp_lapic_id)
                continue;
            stack = kmalloc(AP_STACK_SIZE);
            if (!stack)
                break;
            memset(c, 0, sizeof(*c));
            c->self = c;
            c->id = ncpus;
            c->lapic_id = info->lapic_id;
            c->boot_stack_top = ((uint64_t)stack + AP_STACK_SIZE) & ~15UL;
            proc_cpu_idle_init(c);

            info->extra_argument = (uint64_t)c;
            ncpus++;
            __atomic_store_n(&info->goto_address, ap_entry, __ATOMIC_SEQ_CST);
            if (wait_online(c)) {
                started++;
            } else {
                kprintf("smp: cpu with lapic id %u did not start\n", info->lapic_id);
                ncpus--;
                break;
            }
        }
        kprintf("[ok] smp: %d cpu%s online\n", started + 1, started ? "s" : "");
    }

    ncpu_blob[0] = '0' + (char)(ncpus / 10 % 10);
    ncpu_blob[1] = '0' + (char)(ncpus % 10);
    ncpu_blob[2] = '\n';
    if (ncpu_blob[0] == '0') {
        ncpu_blob[0] = ncpu_blob[1];
        ncpu_blob[1] = '\n';
        devfs_add_blob("ncpu", ncpu_blob, 2);
    } else {
        devfs_add_blob("ncpu", ncpu_blob, 3);
    }
}

int smp_cpu_count(void)
{
    return (int)ncpus;
}
