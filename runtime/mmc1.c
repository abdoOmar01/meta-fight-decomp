/* MMC1 (mapper 1): PRG/CHR banking and mirroring through a 5-bit serial register. */
#include <string.h>
#include "nes.h"
#include "runtime.h"

uint8_t prg_bank;
const uint8_t *bank_ptr;
const uint8_t *FIXED_PTR = prg_rom + FIXED_BANK * 0x4000;
const uint8_t *chr_ptr[8];
uint8_t nt_page[4];

static uint8_t shift, count, control, regs[3];     /* CHR at $0000, CHR at $1000, PRG */

static void update(void) {
    static const uint8_t pages[4][4] = {{0, 0, 0, 0}, {1, 1, 1, 1}, {0, 1, 0, 1}, {0, 0, 1, 1}};
    memcpy(nt_page, pages[control & 3], 4);
    if ((control >> 2 & 3) != 3) fatal("MMC1 PRG mode %d is not supported (the game never uses it)", control >> 2 & 3);
    prg_bank = regs[2] & (PRG_BANKS - 1);
    bank_ptr = prg_rom + prg_bank * 0x4000;
    int lo = regs[0] & 31, hi = regs[1] & 31;
    if (!(control & 0x10)) { lo &= ~1; hi = lo | 1; }       /* 8 KB at once */
    for (int i = 0; i < 4; i++) {
        chr_ptr[i] = chr_rom + lo * 0x1000 + i * 0x400;
        chr_ptr[i + 4] = chr_rom + hi * 0x1000 + i * 0x400;
    }
}

void mapper_reset(void) {
    shift = count = 0;
    control = 0x0C;
    memset(regs, 0, sizeof regs);
    update();
}

static void set(int r, uint8_t v) {
    if (r != 3) ppu_catchup();          /* everything drawn so far used the old settings */
    if (r) regs[r - 1] = v; else control = v;
    update();
}

/* INC on a ROM address writes twice in a row; the MMC1 only sees the first,
 * which has b7 set where the game does this. */
void mapper_write(uint16_t a, uint8_t v) {
    if (v & 0x80) {
        shift = count = 0;
        set(0, control | 0x0C);
        return;
    }
    shift |= (v & 1) << count;
    if (++count < 5) return;
    v = shift;
    shift = count = 0;
    set(a >> 13 & 3, v);
}

/* for C code in src/: all five writes at once */
void mapper_set(int r, uint8_t v) {
    shift = count = 0;
    set(r, v & 31);
}

size_t mapper_state(uint8_t *buf, int save) {
    size_t o = 0;
    STATE_FIELD(buf, o, save, control);
    STATE_FIELD(buf, o, save, regs);
    STATE_FIELD(buf, o, save, shift);
    STATE_FIELD(buf, o, save, count);
    if (buf && !save) update();
    return o;
}
