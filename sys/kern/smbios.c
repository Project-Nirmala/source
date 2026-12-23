#include <smbios.h>
#include <mm.h>
#include <kern.h>

char smbios_vendor[64];
char smbios_product[64];
char smbios_version[64];

static void copy_string(char *out, const uint8_t *s, const uint8_t *end, int index)
{
    size_t n = 0;

    if (!index)
        return;
    while (--index && s < end && *s) {
        while (s < end && *s)
            s++;
        s++;
    }
    while (s < end && *s && n < 63)
        out[n++] = (char)*s++;
    while (n && out[n - 1] == ' ')
        n--;
    out[n] = 0;
}

static void parse_table(const uint8_t *p, const uint8_t *end)
{
    while (end - p >= 4 && p[0] != 127) {
        const uint8_t *strings = p + p[1], *next = strings;

        if (p[1] < 4 || strings > end)
            return;
        while (end - next >= 2 && (next[0] || next[1]))
            next++;
        if (p[0] == 1 && p[1] >= 7) {
            copy_string(smbios_vendor, strings, end, p[4]);
            copy_string(smbios_product, strings, end, p[5]);
            copy_string(smbios_version, strings, end, p[6]);
            return;
        }
        p = next + 2;
    }
}

void smbios_init(uint64_t entry32_pa, uint64_t entry64_pa)
{
    const uint8_t *e;
    uint64_t table = 0;
    uint32_t len = 0;

    if (entry64_pa) {
        e = vmm_map_mmio(entry64_pa, 24);
        if (!memcmp(e, "_SM3_", 5)) {
            memcpy(&len, e + 12, 4);
            memcpy(&table, e + 16, 8);
        }
    }
    if (!table && entry32_pa) {
        e = vmm_map_mmio(entry32_pa, 31);
        if (!memcmp(e, "_SM_", 4)) {
            memcpy(&len, e + 22, 2);
            memcpy(&table, e + 24, 4);
        }
    }
    if (!table || !len)
        return;
    if (len > 65536)
        len = 65536;
    e = vmm_map_mmio(table, len);
    parse_table(e, e + len);
}
