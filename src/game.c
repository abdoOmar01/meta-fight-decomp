/* The parts of the main loop: objects, colours, gauges, doors, checkpoints. */
#include "game.h"
#include "funcs.h"

/* ---- objects ---- */
#define SLOT_AT ((Object *)&objects[object_offset])

void load_object(void) { self = *SLOT_AT; }
void store_object(void) { *SLOT_AT = self; }

ENTRY(f_7_C827, .keeps = X | Y) { load_object(); rY = object_offset; }
ENTRY(f_7_C870, .keeps = X | Y) { store_object(); rY = object_offset; }

/* Bank 6 has the code for the side view, bank 3 that for the view from above. For each
 * type there is an address: the code there only draws, 3 bytes further it also moves. */
enum { TYPES_SIDE = 0x60, TYPES_ABOVE = 0x31 };         /* bank << 4 | table */

void run_object(void) {
    u8 types = SIDE_VIEW ? TYPES_SIDE : TYPES_ABOVE;
    find_table(types, 0x7A);
    object_bank = types >> 4;
    source = word(source + (u8)(self.type - 1) * 2);
    if (!brightness_step) source += 3;
    call_6502(source);
}

ENTRY(f_7_C8EC, .scratch = {OBJECT_TEMPS}) { run_object(); }

void run_objects(void) {
    object_offset = 0;
    for (object_slot = 0; object_slot < SLOTS; object_slot++, object_offset += sizeof(Object)) {
        if (!SLOT_AT->type) continue;
        load_object();
        if (self.blink) self.blink--;
        hook_object_begins();
        run_object();
        hook_object_ends();
        store_object();
        sprites_to_list();
    }
    self.blink = 0;
}

ENTRY(f_7_C8B9, .scratch = {OBJECT_TEMPS}) { run_objects(); }

/* Which block is each of them in? (The original goes one slot too far.) */
void find_blocks(void) {
    for (int at = 0; at < 256; at += sizeof(Object)) {
        object_offset = at;
        if (!SLOT_AT->type) continue;
        load_object();
        self.block = block_index();
        store_object();
    }
    object_offset += sizeof(Object);
}

ENTRY(f_7_C91E) { find_blocks(); }

/* ---- checkpoint: where the game goes on after a death ---- */
/* the last two of the parked tank's variables have changed places */
static u8 *saved_byte(int i) { return &saved_tank[i == 4 ? 5 : i == 5 ? 4 : i]; }

void save_checkpoint(void) {
    saved_x = self.x;
    saved_y = self.y;
    saved_area = area;
    saved_kind = player_kind;
    saved_type = self.type;
    for (int i = 0; i < 6; i++) *saved_byte(i) = parked_tank[i];
}

void restore_checkpoint(void) {
    self.x = saved_x;
    self.y = saved_y;
    area = saved_area;
    player_kind = saved_kind;
    self.type = saved_type;
    for (int i = 0; i < 6; i++) parked_tank[i] = *saved_byte(i);
}

ENTRY(f_7_C4BF, .keeps = X | Y) { save_checkpoint(); }
ENTRY(f_7_C507, .keeps = X | Y) { restore_checkpoint(); }

/* ---- colours ---- */
enum { SHIMMER = 0xC55E, AREA_HEADERS = 0xC93C, COLOURS_ABOVE = 0xC5CC, COLOURS_SIDE = 0xC5D8, BOSS_COLOURS = 0xC5E4 };
/* the last three colours glitter */
void shimmer(void) { palette[29] = palette[30] = palette[31] = rd(SHIMMER + (time & 7)); }
ENTRY(f_7_C54F, .keeps = Y) { shimmer(); }

/* 16 colours of the background, 4 x 4 of the sprites; in a boss fight the
 * background is black, and the last 3 colours are those of the boss */
void load_room_colours(void) {
    if (game_mode & MODE_BOSS) {
        for (int i = 0; i < 16; i++) full_palette[i] = BLACK;
    } else {
        find_table(rd(AREA_HEADERS + area), 0x7A);
        source = word(source);
        for (int i = 0; i < 16; i++) full_palette[i] = rd(source + i);
    }
    int above = ppuctrl & CTRL_HIGH_SPRITES;
    for (int i = 0; i < 12; i++) full_palette[16 + i] = rd((above ? COLOURS_ABOVE : COLOURS_SIDE) + i);
    if (above && game_mode & MODE_BOSS)
        for (int i = 0; i < 3; i++) full_palette[25 + i] = rd(BOSS_COLOURS + (area & 7) * 3 + i);
}

ENTRY(f_7_C566, .scratch = {0x45}) { load_room_colours(); }

/* flashes in all colours */
void flash_background(void) {
    u8 t = time * 4;
    for (int i = 15; i >= 0; i--) palette[i] = full_palette[i] ^ (t = (t + 0x10) & 0x30);
}

void restore_background(void) { memcpy(palette, full_palette, 16); }
void black_background(void) { for (int i = 0; i < 16; i++) palette[i] = full_palette[i] = BLACK; }

ENTRY(f_7_C054, .keeps = X | Y) { flash_background(); rX = 0xFF; }
ENTRY(f_7_C051, .keeps = X | Y) { restore_background(); rX = 0xFF; }
ENTRY(f_7_C0C9, .keeps = X | Y) { black_background(); rX = 0xFF; }

/* tile = how much darker colour X becomes */
void darken(u8 i) { if (full_palette[i] != BLACK) palette[i] = full_palette[i] >= tile ? full_palette[i] - tile : BLACK; }
ENTRY(f_7_CD7D, .keeps = X | Y) { darken(rX); }
void darken_three(u8 i) { for (int n = 1; n <= 3; n++) darken(i + n); }      /* all but the first of a palette */
ENTRY(f_7_C0A2, .keeps = X | Y) { darken_three(rX); }

/* the picture becomes dark, then the main loop goes on with this */
void leave_with(u8 what) { next_action = what; brightness_step |= DARKER; }
ENTRY(f_7_D0C9, .keeps = X | Y) { leave_with(rA); }
void fade_out(void) { brightness_step |= DARKER; }
ENTRY(f_7_F099, .keeps = X | Y) { fade_out(); }

/* brightness_step: b7 becoming brighter, b6 darker, one step per frame. The darker,
 * the more is taken off each colour, until it is black. */
#define DARKEST 8

void fade(void) {
    if (!(brightness_step & (BRIGHTER | DARKER)) || queue_size) return;
    int done = brightness_step & BRIGHTER ? --darkness == 0 : darkness > DARKEST;
    if (done) {
        brightness_step &= 0xFF ^ (BRIGHTER | DARKER);
        return;
    }
    if (!(brightness_step & BRIGHTER)) darkness++;
    u8 less = (darkness << 3) & 0xF0;
    for (int i = 0; i < 32; i++) palette[i] = full_palette[i] >= less ? full_palette[i] - less : BLACK;
}

ENTRY(f_7_C6E3, .scratch = {0x100}) { fade(); }

/* a new picture is there; it is still black */
void fade_in(void) {
    brightness_step = (brightness_step & PAUSED) | BRIGHTER;
    darkness = DARKEST;
    black_palette();
    enable_nmi();
    wait_frame();
    show_screen();
}

ENTRY(f_7_F081, .keeps = Y, .waits = 1) { fade_in(); }

/* ---- pictures ---- */
enum { BACKGROUNDS = 0xC627, SPRITE_BANKS = 0xC637, BOSS_BACKGROUNDS = 0xC647, EDITOR_SPRITES = 7 };

void choose_pictures(void) {
    chr_background = game_mode & MODE_BOSS ? rd(BOSS_BACKGROUNDS + (area & 7)) : rd(BACKGROUNDS + area);
    chr_sprites = game_mode & MODE_EDITOR ? EDITOR_SPRITES : rd(SPRITE_BANKS + area);
}

ENTRY(f_7_C5FC) { choose_pictures(); }

/* seen from above, sprites are 8 x 16 */
void choose_sprite_size(void) {
    if (game_mode & MODE_EDITOR || SIDE_VIEW) ppuctrl &= 0xFF ^ CTRL_HIGH_SPRITES;
    else ppuctrl |= CTRL_HIGH_SPRITES;
    wr(PPUCTRL, ppuctrl);
}

ENTRY(f_7_C67F, .keeps = X | Y) { choose_sprite_size(); }

/* ---- energy ---- */
#define GAUGE_SHAPES 0xC740     /* frame of the gauges: above, side view */
enum { FULL_ENERGY_Y = 0xC0, OTHER_Y = 0x80, GAUGE_X = 0x10 };

/* from the bottom up: segments that are full, partly full or empty */
static void draw_gauge(u8 value, u8 y, u8 colours) {
    int high = ppuctrl & CTRL_HIGH_SPRITES;
    int parts = high ? 2 : 4, height = high ? 16 : 8, worth = high ? 0x80 : 0x40;
    attributes = colours;
    screen_x = GAUGE_X;
    screen_y = y;
    while (parts--) {
        int level = value < 0x1F ? 0 : value < 0x3F ? 1 : value < 0x5F ? 2 : value < 0x7F ? 3 : 4;
        screen_y -= height;
        tile = high ? 0x7E - 2 * level : 0x59 + (level > 2 ? 2 : level);
        draw_sprite();
        value = value >= worth ? value - worth : 0;
    }
}

void draw_gauges(void) {
    int above = ppuctrl & CTRL_HIGH_SPRITES;
    hook_gauge();
    source = word(GAUGE_SHAPES);
    screen_x = screen_y = attributes = 0;
    draw_shape_of(above ? 0 : 1);
    draw_gauge(player.health, FULL_ENERGY_Y, 0);
    if (above) draw_gauge(gun_power, OTHER_Y, 1);
    else if (equipment & HAS_HOVER) draw_gauge(hover_fuel, OTHER_Y, 1);
    sprites_to_list();
}

ENTRY(f_7_C722, .scratch = {0x100}) { draw_gauges(); }
ALSO(f_7_C789, f_7_C7F6)

/* ---- doors ---- */
/* Three lists: area, column and row of each door. Entries 2n and 2n + 1 belong together. */
#define DOORS 0xEAD0

void use_door(void) {
    u16 lists = word(DOORS), areas = word(lists), columns = word(lists + 2), rows = word(lists + 4);
    source = lists;
    for (int i = 0; i < 256; i++) {
        if (rd(areas + i) != area || rd(columns + i) != self.x >> 8 || rd(rows + i) != self.y >> 8) continue;
        i ^= 1;
        area = rd(areas + i);
        self.x = (self.x & 0xFF) | rd(columns + i) << 8;
        self.y = (self.y & 0xFF) | rd(rows + i) << 8;
        return;
    }
}

ENTRY(f_7_C69C, .scratch = {0x100, 0x01, 0x02, 0x03, 0x04, 0x05}) { use_door(); }
