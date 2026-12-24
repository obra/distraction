// Execute the installed Plus boot selector on RV32. Only the memory-mapped
// services below are simulated. The linked program has no hardware transport.
#include <stdint.h>

typedef struct { uint32_t offset, size; } Region;
typedef struct { uint32_t sequence, label[5], state, crc; } Entry;
typedef struct {
    Region info, factory, test, slots[16];
    uint32_t count, subtype;
} Boot;

static const Boot layout = {
    .info = {0xe000, 8192},
    .slots = {{0x10000, 0x640000}, {0x650000, 0x640000}},
    .count = 2
};
static const Entry *const original = (const Entry *)0x30000;
static const Entry *const trial = (const Entry *)0x31000;
static const Entry *const recovery = (const Entry *)0x32000;
static Entry second;
extern int select_slot(const Boot *);
extern void load_slot(const Boot *, int);

__asm__(".globl _start\n_start: li sp, 0x100000\ncall run");
static __attribute__((noreturn)) void finish(unsigned status) {
    unsigned args[] = {0x20026, status};
    register unsigned op __asm__("a0") = 0x20; // SYS_EXIT_EXTENDED
    register void *arg __asm__("a1") = args;
    __asm__ volatile(".balign 4\n.option push\n.option norvc\n"
                     "slli zero,zero,31\nebreak\nsrai zero,zero,7\n.option pop"
                     : : "r"(op), "r"(arg) : "memory");
    __builtin_unreachable();
}
#define check(test) do { if (!(test)) finish(__LINE__); } while (0)

int read_entries(const Region *info, Entry *entries) {
    check(info->offset == 0xe000 && info->size == 8192);
    entries[0] = *original;
    entries[1] = second;
    return 0;
}

int write_entry(const Entry *entry, unsigned address, unsigned encrypted) {
    check(address == 0xf000 && !encrypted);
    second = *entry;
    return 0;
}

int flash_encrypted(void) { return 0; }

uint32_t rom_crc(uint32_t crc, const uint8_t *data, unsigned length) {
    crc = ~crc;
    while (length--) {
        crc ^= *data++;
        for (int i = 0; i < 8; ++i)
            crc = (crc >> 1) ^ ((crc & 1) ? 0xedb88320u : 0);
    }
    return ~crc;
}

void *rom_fill(uint8_t *dst, int value, unsigned len) {
    for (unsigned i = 0; i < len; ++i) dst[i] = value;
    return dst;
}

// For the last scenario, the image validator rejects app1. The bootloader
// must attempt app0 next and hand it off for execution.
static int attempts;
int validate_image(const Region *region, void *metadata) {
    (void)metadata;
    check(attempts < 2 && region->offset == layout.slots[1 - attempts].offset);
    return ++attempts == 1 ? -1 : 0;
}

void report_invalid(int slot) { check(slot == 1); }
void update_rtc(const Region *app) { check(app->offset == 0x10000); }
void handoff(void) {
    check(attempts == 2);
    finish(0);
}

void run(void) {
    second = *recovery;
    check(select_slot(&layout) == 0);
    for (int launch = 0; launch < 3; ++launch) {
        second = *trial;
        check(select_slot(&layout) == 1 && second.state == 1);
        check(select_slot(&layout) == 0 && second.state == 4);
        check(select_slot(&layout) == 0);
    }

    second = *trial;
    second.crc ^= 1;
    check(select_slot(&layout) == 0);
    rom_fill((uint8_t *)&second, 0xff, sizeof(second));
    check(select_slot(&layout) == 0);

    second = *trial;
    check(select_slot(&layout) == 1 && second.state == 1);
    second.state = 2; // Healthy Home confirms app1. A recovery record still selects app0.
    for (int boot = 0; boot < 3; ++boot) check(select_slot(&layout) == 1 && second.state == 2);
    second = *recovery;
    check(select_slot(&layout) == 0);

    second = *trial;
    int slot = select_slot(&layout);
    check(slot == 1);
    load_slot(&layout, slot);
    finish(__LINE__);
}
