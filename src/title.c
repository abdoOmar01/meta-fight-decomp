/* Pictures and menus outside the game: title, story, "entering area", rest, continue, weapons. */
#include "game.h"
#include "funcs.h"

#define DARK (darkness > 8)
#define PRESSED(buttons) (pressed[0] & (buttons))

/* ---- helpers ---- */
void load_colours(u16 at, int count) { for (int i = 0; i < count; i++) full_palette[i] = rd(at + i); }

static void start_of_names(void) {
    rd(PPUSTATUS);
    wr(PPUADDR, 0x20);
    wr(PPUADDR, 0x00);
}

/* a packed picture with its colour areas; the screen must be off */
#define PICTURES 0x22           /* bank << 4 | table */
void unpack_screen(u8 number) {
    find_table(PICTURES, 0x7A);
    source = word(source + number * 2);
    unpack_picture();
}

void new_screen(u8 number) {
    empty_screen();
    start_of_names();
    unpack_screen(number);
}

ENTRY(f_7_E3F2) { unpack_screen(rA); }

/* what the bosses stand in front of */
enum { BOSS_SCREENS = 0xC677, LAST_BOSS_SCREEN = 10 };
void draw_boss_picture(void) {
    empty_screen();
    start_of_names();
    int last = (area & 7) == 7 && bosses_beaten & 0x80;
    unpack_screen(last ? LAST_BOSS_SCREEN : rd(BOSS_SCREENS + (area & 7)));
}

ENTRY(f_7_C64F) { draw_boss_picture(); }

static void write_at(u8 x, u8 y, u8 *text) {
    name_x = x;
    name_y = y;
    *text = write_text(*text);
}

static void small_sprites(void) {
    ppuctrl &= 0xFF ^ CTRL_HIGH_SPRITES;
    wr(PPUCTRL, ppuctrl);
}

/* one frame after the other, while the picture becomes brighter or darker */
static void wait_brighter(void) { do { wait_frame(); fade(); } while (brightness_step & BRIGHTER); }
static void wait_darker(void) { do { wait_frame(); fade(); } while (brightness_step & DARKER); }

/* ---- title ---- */
enum { TITLE_SCREEN = 2, TITLE_COLOURS = 0xDF66 };

static void draw_glint(void) {
    screen_x = 0xAC;
    screen_y = 0x37;
    attributes = 0;
    tile = 0xCF;
    draw_group(WIDE_4);
    sprites_to_list();
}

static void show_title(void) {
    chr_background = chr_sprites = 0x16;
    for (int i = 0; i < 32; i++) full_palette[i] = BLACK;
    load_colours(TITLE_COLOURS, 20);
    new_screen(TITLE_SCREEN);
    ppuctrl |= CTRL_HIGH_SPRITES;
    fade_in();
    do {
        wait_frame();
        draw_glint();
        fade();
    } while (!PRESSED(BUTTON_START));
    fade_out();
    do {
        wait_frame();
        draw_glint();
        fade();
    } while (!DARK);
}

/* The developers could choose an area here: with b7 of the last byte but 12 in the ROM. */
#define DEVELOPER 0xFFF3        /* b7 choice of the area, b6 keys on the second controller */
enum { AREA_TEXT = 0xDEE4, AREA_COLOURS = 0xDEE0 };
#define chosen ram[1]

static void choose_area(void) {
    screen_x = 0x70;
    screen_y = 0x97;
    attributes = darkness << 3 & 0xF0;  /* the original takes what fade() has left behind */
    draw_hex(chosen + 1);
    sprites_to_list();
    if (!darkness && PRESSED(BUTTON_START)) fade_out();
    if (PRESSED(BUTTON_UP)) {
        if (chosen + 1 < 16) chosen++;
    } else if (PRESSED(BUTTON_DOWN)) {
        if (chosen) chosen--;
    }
}

static void show_area_choice(void) {
    empty_screen();
    chr_background = chr_sprites = 7;
    source = word(AREA_TEXT);
    u8 text = 0;
    for (int y = 10; y <= 14; y += 2) write_at(8, y, &text);
    run_vram_queue();
    black_palette();
    for (int i = 0; i < 4; i++) full_palette[i] = full_palette[16 + i] = rd(AREA_COLOURS + i);
    fade_in();
    do {
        wait_frame();
        fade();
        choose_area();
    } while (!DARK);
}

/* -> the area to begin with, from 0 */
u8 choose_start(void) {
    show_title();
    chosen = 0;
    if (rd(DEVELOPER) & 0x80) show_area_choice();
    return chosen;
}

ENTRY(f_7_DE2E, .keeps = A, .waits = 1, .scratch = {0x100}) { rA = choose_start(); }
ALSO(f_7_DE89, f_7_DECE, f_7_DF08, f_7_DF41, f_7_DF57)

/* ---- story ---- */
/* The tank sets out; then a face speaks until the music says that it is over. */
enum { STORY_SCREEN = 1, STORY_COLOURS = 0xE03D, MOUTH = 0xE010, FACE_TURNS = 0xE013, FACE_TURNS_BACK = 0xE017 };
#define mouth ram[1]

static void draw_face(u8 shape) {
    screen_x = 0x7C;
    screen_y = 0xAB;
    attributes = 0;
    draw_shape(shape);
    sprites_to_list();
}

static void turn_face(u16 shapes, int frames) {
    while (--frames >= 0) {
        draw_face(rd(shapes + frames / 4));
        wait_frame();
    }
}

void show_story(void) {
    chr_background = 0x1D;
    chr_sprites = 0x1E;
    black_palette();
    load_colours(STORY_COLOURS, 28);
    new_screen(STORY_SCREEN);
    fade_in();
    do {
        fade();
        wait_frame();
    } while (darkness);
    stop_sound();
    play_area_music();
    if (area != 8) return;
    sound_cue = mouth = 0;
    do {
        if (++mouth == 3) mouth = 0;
        draw_face(rd(MOUTH + mouth));
        wait_frame();
    } while (!sound_cue);
    play_sound(0x4E);
    turn_face(FACE_TURNS, 16);
    for (int i = 0; i <= 40; i++) wait_frame();
    turn_face(FACE_TURNS_BACK, 12);
    sound_cue = 0;
    do wait_frame(); while (!sound_cue);
    fade_out();
    do {
        fade();
        wait_frame();
    } while (!DARK);
}

ENTRY(f_7_DF7A, .waits = 1, .scratch = {TEMPS}) { show_story(); }
ALSO(f_7_E01A, f_7_E02E, f_7_E3B5)

/* ---- "entering area" ---- */
enum { ENTERING_TEXT = 0xE0CA, ENTERING_COLOURS = 0xE0C6 };

void show_entering(void) {
    empty_screen();
    chr_background = 7;
    source = word(ENTERING_TEXT);
    u8 text = 0;
    write_at(9, 13, &text);
    write_at(13, 15, &text);
    write_digit((area & 7) + 1);
    run_vram_queue();
    black_palette();
    load_colours(ENTERING_COLOURS, 4);
    fade_in();
    wait_brighter();
    for (int i = 0; i < 60; i++) wait_frame();
    fade_out();
    wait_darker();
}

ENTRY(f_7_E059, .waits = 1, .scratch = {TEMPS}) { show_entering(); }
ALSO(f_7_E0B7)

/* ---- lives, continue ---- */
enum { CONTINUE_TEXT = 0xE184, LIVES_TEXT = 0xE219, MENU_COLOURS = 0xE1A8, MARKS = 0x1C };

static void load_menu_colours(void) {
    black_palette();
    for (int i = 0; i < 4; i++) {
        full_palette[i] = rd(MENU_COLOURS + i);
        full_palette[16 + i] = rd(MENU_COLOURS + 4 + i);
    }
}

#define ending_game ram[1]
static void choose_continue(void) {
    if (!darkness) {
        if (PRESSED(BUTTON_UP)) ending_game = 0;
        else if (PRESSED(BUTTON_DOWN)) ending_game = 1;
    }
    if (pressed_once[0] & BUTTON_SELECT) ending_game ^= 1;
    screen_y = ending_game ? 0x7F : 0x67;
    screen_x = 0x48;
    attributes = 0;
    draw_shape(MARKS + (time >> 2 & 3));
    sprites_to_list();
    if (PRESSED(BUTTON_START)) fade_out();
}

/* -> the player wants to end the game */
int show_continue(void) {
    empty_screen();
    chr_background = 7;
    chr_sprites = 0;
    small_sprites();
    source = word(CONTINUE_TEXT);
    u8 text = 0;
    write_at(11, 13, &text);
    write_at(11, 16, &text);
    run_vram_queue();
    load_menu_colours();
    ending_game = 0;
    fade_in();
    do {
        wait_frame();
        fade();
        choose_continue();
    } while (!DARK);
    return ending_game;
}

ENTRY(f_7_E0E0, .keeps = A | ZERO, .waits = 1, .scratch = {0x100}) { rA = show_continue(); NZ(rA); }
ALSO(f_7_E133, f_7_E193)

void show_lives(void) {
    empty_screen();
    chr_background = chr_sprites = 7;
    small_sprites();
    source = word(LIVES_TEXT);
    u8 text = 0;
    write_at(11, 13, &text);
    name_x = 16;
    name_y = 13;
    write_digit(lives);
    load_menu_colours();
    fade_in();
    for (int i = 0; i < 100; i++) {
        wait_frame();
        fade();
    }
    fade_out();
    do {
        wait_frame();
        fade();
    } while (!DARK);
}

ENTRY(f_7_E1B4, .waits = 1, .scratch = {TEMPS}) { show_lives(); }

/* ---- weapons and upgrades ---- */
enum { WEAPON_SCREEN = 0, WEAPON_COLOURS = 0xE304, UPGRADES = 0xE35A, WEAPONS = 3 };

/* each part of the tank that was found: place, then its tiles */
static void show_upgrades(void) {
    for (int i = 0; i < 8; i++) {
        if (!(upgrades >> i & 1)) continue;
        source = word(word(UPGRADES) + i * 2);
        name_x = rd(source);
        name_y = rd(source + 1);
        if (name_x & 0x80) continue;
        source += 2;
        draw_tiles();
        run_vram_queue();
    }
}

static void show_ammunition(void) {
    name_x = 11;
    name_y = 24;
    for (int i = 0; i < WEAPONS; i++, name_x += 4) {
        write_number(ammunition[i]);
        run_vram_queue();
    }
}

static void draw_weapon(u8 x, u8 number) {
    screen_x = x;
    tile = number;
    draw_group(WIDE_2);
}

static void choose_weapon(void) {
    u8 way = PRESSED(BUTTON_LEFT | BUTTON_RIGHT);
    if (way == BUTTON_LEFT || way == BUTTON_RIGHT) {
        weapon += way == BUTTON_RIGHT ? 1 : -1;
        play_sound(0x19);
    }
    if (weapon & 0x80) weapon = 0;
    else if (weapon >= WEAPONS) weapon = WEAPONS - 1;
    screen_x = 0x50 + weapon * 32;
    screen_y = 0xAF;
    if (time & 2) {             /* a frame around it */
        attributes = 1;
        tile = 0x5A;
        draw_sprite();
        screen_x += 24;
        attributes = 0x41;
        draw_sprite();
    }
    attributes = 0;
    draw_weapon(0x5C, 0x84);
    draw_weapon(0x7C, 0x88);
    draw_weapon(0x9C, 0x86);
    sprites_to_list();
}

void show_weapons(void) {
    chr_sprites = 0x10;
    chr_background = 0x15;
    empty_screen();
    start_of_names();
    unpack_screen(WEAPON_SCREEN);
    load_colours(WEAPON_COLOURS, 16);
    show_upgrades();
    show_ammunition();
    ppuctrl |= CTRL_HIGH_SPRITES;
    wr(PPUCTRL, ppuctrl);
    show_screen();
    fade_in();
    wait_brighter();
    do {
        wait_frame();
        choose_weapon();
    } while (!(pressed_once[0] & BUTTON_START));
    fade_out();
    wait_darker();
}

ENTRY(f_7_E220, .waits = 1, .scratch = {TEMPS}) { show_weapons(); }
ALSO(f_7_E279, f_7_E2F8, f_7_E314, f_7_E390)
