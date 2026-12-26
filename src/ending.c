/* After the last boss: the enemy's base sinks, then the credits. */
#include "game.h"
#include "funcs.h"

/* No object is there, so the fields of the current one count here. */
#define step self.timer
#define lines_wait self.more

/* ---- the base sinks ---- */
enum { SEA_SCREEN = 8, SEA_COLOURS = 0xDD06, DAWN = 0xDD44, RUMBLE = 3, FANFARE = 0x17 };
enum { BASE_X = 0x80, BASE_Y = 0x77 };

static void three_rows(void) {
    for (int i = 0; ; i++) {
        draw_group(WIDE_3);
        if (i == 2) return;
        screen_y += 8;
        if (tile != 0xD9) tile++;
    }
}

static void draw_base(void) {
    attributes = 0;
    tile = 0xD6;
    three_rows();
}

static void draw_sea(void) {    /* in front of the base */
    attributes = 0x22;
    tile = 0xD9;
    three_rows();
}

static void base_stands(void) {
    screen_x = BASE_X;
    screen_y = BASE_Y;
    draw_base();
    sprites_to_list();
}

static void base_sinks(void) {
    screen_x = BASE_X;
    scroll_y = time & (step >= 0x20 && step < 0xE0 ? 3 : 1);
    u8 y = BASE_Y - scroll_y;
    screen_y = y + 0x18;
    draw_sea();
    screen_y = y;
    if (step >= 0xC0) return;
    screen_y += step >> 3;
    draw_base();
    sprites_to_list();
}

/* the first 8 colours, in 4 steps */
static void dawn(void) {
    if ((step & 0xE7) != 0x80) return;
    for (int i = 0; i < 8; i++) palette[i] = full_palette[i] = rd(DAWN + (step & 0x18) + i);
}

#define BIRD_TILES 0xDE2B
#define wings ram[4]
static void draw_bird(void) {
    screen_y = 0x63;
    screen_x = 0x9C - scroll_x;
    attributes = 1;
    if (!(time & 7)) wings++;
    if (wings >= 3) wings = 0;
    tile = rd(BIRD_TILES + wings);
    draw_group(SQUARE);
    sprites_to_list();
}

void show_base_sinking(void) {
    new_screen(SEA_SCREEN);
    fade_in();
    load_colours(SEA_COLOURS, 32);
    chr_background = chr_sprites = 0x1F;
    step = 0xC0;
    do {
        wait_frame();
        base_stands();
        if (!(time & 3)) fade();
    } while (--step);
    do {
        wait_frame();
        base_sinks();
        if (!(time & 3)) play_sound(RUMBLE);
    } while (++step);
    scroll_x = scroll_y = 0;
    do {
        wait_frame();
        dawn();
    } while (++step);
    play_sound(FANFARE);
    sound_cue = 0;
    do {                        /* the picture scrolls to the right */
        wait_frame();
        scroll_x = step;
        if (scroll_x >= 0x98) draw_bird();
    } while (time & 1 || ++step);
    scroll_x = 0;
    scroll_page = 1;
    do {
        wait_frame();
        draw_bird();
    } while (!sound_cue);
    sound_cue = 0;
    fade_out();
    do {
        wait_frame();
        if (!(time & 3)) fade();
        draw_bird();
    } while (darkness <= 8);
}

ENTRY(f_7_DC50, .waits = 1, .scratch = {TEMPS}) { show_base_sinking(); }
ALSO(f_7_DCFA, f_7_DD26, f_7_DD64, f_7_DD8C, f_7_DDAC, f_7_DDBA, f_7_DDFD, f_7_E3E0, f_7_E3FF)

/* ---- credits ---- */
enum { CREDIT_COLOURS = 0xE620, CREDITS = 0xE769, FRAMES_PER_LINE = 0xE594, LAST_SCREEN = 0xE64C };
enum { NEXT_LINE = 0x2F, END = 0xFF, TEXT_X = 14, TEXT_WIDTH = 18, ROWS = 30 };

/* a portrait of 5 x 8 high sprites, with a black bar at its side that hides the text */
static void draw_bar(void) {
    tile = 0x7E;
    for (int i = 0; ; i++) {
        draw_group(MIRRORED_2);
        if (i == 4) break;
        screen_y += 16;
    }
    sprites_to_list();
}

static void draw_portrait(void) {
    attributes = 0;
    screen_x = 0x3C;
    screen_y = 0xFF;
    draw_bar();
    screen_y = 0x9F;
    draw_bar();
    screen_y = 0x4F;
    tile = 0x86;
    for (int row = 0; row < 5; row++) {
        u8 first = tile;
        screen_x = 0x20;
        for (int i = 0; i < 8; i++) {
            draw_sprite();
            screen_x += 8;
            tile += 0x10;
        }
        sprites_to_list();
        tile = first + 2;
        screen_y += 16;
    }
}

static void portrait_frame(void) {
    draw_portrait();
    wait_frame();
}

/* 4 pixels up; name_y follows the tile at the top */
static void scroll_line(void) {
    do {
        do portrait_frame(); while (--lines_wait);
        lines_wait = rd(FRAMES_PER_LINE);
        scroll_y++;
    } while (scroll_y & 3);
    if (scroll_y & 7) return;
    if (++name_y == ROWS) name_y = scroll_y = 0;
}

static void begin_line(void) {
    locate_name();
    queue_begin(QUEUE_ROW);
}

/* what comes in below, before it is written again */
static void clear_line(void) {
    name_x = TEXT_X;
    begin_line();
    for (int i = 0; i < TEXT_WIDTH; i++) queue_byte(0);
    queue_end();
}

/* -> the character that ended it */
static u8 write_credit(void) {
    u8 n = 0, c;
    begin_line();
    while ((c = rd(source + n++)) != NEXT_LINE && c != END) queue_byte(c);
    queue_end();
    source += n;
    return c;
}

static void show_credits(void) {
    source = word(CREDITS);
    name_y = 0;
    for (;;) {
        clear_line();
        scroll_line();
        u8 row = name_y;
        name_y = (row + ROWS - 1) % ROWS;
        name_x = TEXT_X;
        u8 last = write_credit();
        name_y = row;
        if (last == END) break;
        scroll_line();
    }
    scroll_line();
    do {
        clear_line();
        scroll_line();
    } while (!sound_cue);
}

/* the last picture: a list of address, tiles, $FF */
static void show_last_screen(void) {
    portrait_frame();
    for (int i = 0; i < 16; i++) palette[i] = BLACK;
    portrait_frame();
    scroll_y = 0;
    source = word(LAST_SCREEN);
    for (;;) {
        draw_portrait();
        u8 n = 0, high, c;
        vram_address = (vram_address & 0xFF00) | rd(source + n++);
        if (!(high = rd(source + n))) break;
        vram_address = high << 8 | (vram_address & 0xFF);
        n++;
        queue_begin(QUEUE_ROW);
        while ((c = rd(source + n++)) != END) queue_byte(c);
        queue_end();
        source += n;
        wait_frame();
    }
    wait_frame();
    for (tile = 0x50; ; ) {     /* it becomes brighter */
        u8 less = tile;
        portrait_frame();
        tile = less;
        if (time & 3) continue;
        tile -= 0x10;
        if (tile & 0x80) break;
        for (int i = 15; i >= 0; i--) darken(i);
    }
    do portrait_frame(); while (!(pressed_once[0] & BUTTON_START));
}

void show_ending(void) {
    lines_wait = 1;
    chr_background = chr_sprites = 0x17;
    empty_screen();
    rd(PPUSTATUS);
    wr(PPUADDR, 0x23);
    wr(PPUADDR, 0xC0);
    for (int i = 0; i < 64; i++) wr(PPUDATA, 0xFF);
    ppuctrl |= CTRL_HIGH_SPRITES;
    wr(PPUCTRL, ppuctrl);
    name_x = name_y = 0;
    black_palette();
    load_colours(CREDIT_COLOURS, 20);
    for (int i = 0; i < 20; i++) palette[i] = full_palette[i];
    show_screen();
    for (int i = 0; i < 60; i++) portrait_frame();
    show_credits();
    show_last_screen();
}

ENTRY(f_7_E40A, .waits = 1, .scratch = {TEMPS}) { show_ending(); }
ALSO(f_7_E43C, f_7_E44C, f_7_E485, f_7_E493, f_7_E4AD, f_7_E4C2, f_7_E4EC, f_7_E529, f_7_E54B, f_7_E568, f_7_E595, f_7_E5F2)
ALSO(f_7_E60F, f_7_E634)
