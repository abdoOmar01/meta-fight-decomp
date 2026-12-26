/* Frame interrupt, bank switching, controllers and waiting. */
#include "game.h"
#include "funcs.h"

/* ---- banks ---- */
/* The register of the MMC1 takes 5 writes. An interrupt in between would spoil
 * it, so the original then puts the interrupt off until the bank is there. */
enum { NMI_WAITING = 0x80,      /* the game is ready for the next picture */
       NMI_NOT_NOW = 0x40, NMI_PUT_OFF = 0x20 };
#define SOUND_BANK 5

void map_bank(u8 bank) {
    code_bank = bank;
    mapper_set(MAP_CODE, bank);
    nmi_state = 0;
}

ENTRY(f_7_EF9D, .keeps = X | Y) { map_bank(rA); }

/* Each bank begins with a list of its tables. */
void find_table(u8 which, u8 variable) {
    map_bank(which >> 4);
    u16 at = word(0x8000 + (which & 15) * 2);
    ram[variable] = at & 0xFF;
    ram[(u8)(variable + 1)] = at >> 8;
}

#define SOURCE 0x7A
ENTRY(f_7_F35C, .keeps = X | Y) { find_table(rA, SOURCE); rX = SOURCE; rY = 0; }
ENTRY(f_7_F35E, .keeps = X | Y) { find_table(rA, rX); rY = 0; }

/* source = entry number A of the table at source */
ENTRY(f_7_F479, .keeps = X | Y) {
    source = word(source + rA * 2);
    rX = source & 0xFF;
    rY = 0;
}

ENTRY(f_7_F385) { source = word(source + rY); }
ENTRY(f_7_F46C, .keeps = X | Y) { source += rY; rY = 0; }

/* ---- picture on and off ---- */
void show_screen(void) { ppumask |= MASK_SHOW; }
void hide_screen(void) { ppumask &= 0xFF ^ MASK_SHOW; wr(PPUMASK, ppumask); }

ENTRY(f_7_F066, .keeps = X | Y) { show_screen(); }
ENTRY(f_7_F06D, .keeps = X | Y) { hide_screen(); }

void enable_nmi(void) { ppuctrl |= CTRL_NMI; wr(PPUCTRL, ppuctrl); }
void disable_nmi(void) { ppuctrl &= ~CTRL_NMI; wr(PPUCTRL, ppuctrl); }

ENTRY(f_7_F2C0, .keeps = X | Y) { enable_nmi(); }
ENTRY(f_7_F2CA, .keeps = X | Y) { disable_nmi(); }

ENTRY(f_7_F239, .keeps = X | Y) {
    ppuctrl &= ~CTRL_COLUMNS;
    wr(PPUCTRL, ppuctrl);
}

#define BLACK 0x0F
void black_palette(void) { for (int i = 0; i < 32; i++) palette[i] = BLACK; }

ENTRY(f_7_F077, .keeps = X | Y) { black_palette(); rX = 0xFF; }

/* ---- waiting ---- */
#define WAIT_LOOP 11            /* clock cycles of one round in the original */

/* The random number depends on how long the game had to wait. */
void wait_frame(void) {
    nmi_state = NMI_WAITING;
    while (nmi_state & NMI_WAITING) {
        uint64_t start = cycles;
        wait_for_interrupt();
        random += (cycles - start) / WAIT_LOOP;
    }
}

ENTRY(f_7_F2B5, .keeps = X | Y, .waits = 1) { wait_frame(); }
ALSO(f_7_F2B9)

/* ---- controllers ---- */
#define REPEAT_AFTER 25         /* frames that buttons must be held */
#define REPEAT_AGAIN 5

static void read_controllers(void) {
    wr(JOY1, pad_strobe + 1);
    wr(JOY1, pad_strobe);
    u8 now[2] = {0, 0};
    for (int i = 0; i < 8; i++)
        for (int pad = 0; pad < 2; pad++) now[pad] = now[pad] << 1 | ((rd(JOY1 + pad) & 3) != 0);
    for (int pad = 0; pad < 2; pad++) {
        pressed_once[pad] = pressed[pad] = now[pad] & ~held[pad];
        held[pad] = now[pad];
    }
    if (pressed[0] | pressed[1] || !(held[0] | held[1])) {
        repeat_time = 0;
    } else if (++repeat_time >= REPEAT_AFTER) {
        pressed[0] = held[0];
        pressed[1] = held[1];
        repeat_time = REPEAT_AFTER - REPEAT_AGAIN;
    }
    if (pressed[0]) pressed[0] = held[0];
}

ENTRY(f_7_F24D) { read_controllers(); }

/* ---- the interrupt ---- */
#define OAM_HIDDEN 0xF0

void hide_sprites(void) {
    hook_frame();
    new_sprites_size = sprites_end = 0;
    for (int i = 0; i < 256; i += 4) oam[i] = OAM_HIDDEN;
}

ENTRY(f_7_F52F, .keeps = Y) { hide_sprites(); }

static void write_palette(void) {
    ppuctrl &= ~CTRL_COLUMNS;
    wr(PPUCTRL, ppuctrl);
    rd(PPUSTATUS);
    wr(PPUADDR, 0x3F);
    wr(PPUADDR, 0x00);
    for (int i = 0; i < 32; i++) wr(PPUDATA, palette[i] & 0x3F);
    /* leave the palette's addresses, or the screen shows the colour that is selected */
    wr(PPUADDR, 0x3F);
    wr(PPUADDR, 0x00);
    wr(PPUADDR, 0x00);
    wr(PPUADDR, 0x00);
}

static void set_scroll(void) {
    ppuctrl = (ppuctrl & 0xFE) | (scroll_page & 1);
    wr(PPUCTRL, ppuctrl);
    rd(PPUSTATUS);
    wr(PPUSCROLL, scroll_x);
    wr(PPUSCROLL, scroll_y);
}

static void frame_interrupt(void) {
    if (nmi_state & NMI_WAITING) {
        nmi_state = 0;
        wr(PPUMASK, 0);
        wr(OAMADDR, 0);
        wr(OAMDMA, 0x02);
        if (!queue_size) write_palette();       /* there is no time for both */
        run_vram_queue();
        set_scroll();
        mapper_set(MAP_CHR_SPRITES, chr_sprites);
        mapper_set(MAP_CHR_BACKGROUND, chr_background);
        wr(PPUMASK, ppumask);
        hide_sprites();
        frame_count++;
        read_controllers();
    }
    time++;
    mapper_set(MAP_CODE, SOUND_BANK);
    call_6502(0xEC45);
    mapper_set(MAP_CODE, code_bank);
}

ENTRY(f_7_F4C0) { frame_interrupt(); }
ALSO(f_7_F014, f_7_F03C, f_7_EFE6, f_7_EFD2, f_7_EFBE)

ENTRY(f_7_F4A6, .keeps = A | X | Y, .interrupt = 1) {
    u8 a = rA, x = rX, y = rY;
    if (nmi_state & NMI_NOT_NOW) nmi_state = NMI_PUT_OFF;
    else frame_interrupt();
    rA = a;
    rX = x;
    rY = y;
}
