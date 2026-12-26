/* Sprites. Everything is collected in new_sprites; at the end of each object it
 * goes on to the list for the picture chip. */
#include "game.h"
#include "funcs.h"

enum { FLIP_X = 0x40, FLIP_Y = 0x80 };

static void put_sprite(u8 x, u8 y, u8 number, u8 attr) {
    u8 *s = &new_sprites[new_sprites_size];
    s[0] = y;
    s[1] = number;
    s[2] = attr;
    s[3] = x;
    new_sprites_size += 4;
}

/* The NES shows 64 sprites, and 8 per line. The list is filled forwards in one
 * picture and backwards in the next, so that not always the same ones are missing.
 * (The wide picture has its own list, see runtime/wide.c.) */
void sprites_to_list(void) {
    hook_sprites_copied();
    if (!new_sprites_size) return;
    u8 at;
    if (frame_count & 1) {
        at = sprites_end >= new_sprites_size ? sprites_end - new_sprites_size : -new_sprites_size;
        sprites_end = at;
    } else {
        at = sprites_end;
        if (at + new_sprites_size > 0xFF) return;
        sprites_end += new_sprites_size;
    }
    for (int i = 0; i < new_sprites_size; i++) oam[at++] = new_sprites[i];
    new_sprites_size = 0;
}

ENTRY(f_7_F541) { sprites_to_list(); }

/* ---- groups of sprites ---- */
/* Tiles are numbered in columns of 16. With x and y as the centre: */
typedef struct { s8 x, y; u8 number, flip; } Part;
static const struct { int count; Part part[4]; } groups[] = {
    [MIRRORED_2] = {2, {{-4, 0, 0x00, 0}, {4, 0, 0x00, FLIP_X}}},
    [WIDE_2] = {2, {{-4, 0, 0x00}, {4, 0, 0x10}}},
    [MIRRORED_3] = {3, {{-8, 0, 0x00}, {0, 0, 0x10}, {8, 0, 0x00, FLIP_X}}},
    [WIDE_3] = {3, {{-8, 0, 0x00}, {0, 0, 0x10}, {8, 0, 0x20}}},
    [SQUARE] = {4, {{-4, -4, 0x00}, {4, -4, 0x10}, {-4, 4, 0x01}, {4, 4, 0x11}}},
    [WIDE_4] = {4, {{-12, 0, 0x00}, {-4, 0, 0x10}, {4, 0, 0x20}, {12, 0, 0x30}}},
    [HIGH_2] = {2, {{0, -4, 0x00}, {0, 4, 0x01}}},
};

/* uses screen_x, screen_y, tile, attributes */
void draw_group(int kind) {
    if (kind < 1 || kind >= (int)(sizeof groups / sizeof *groups)) return;
    for (int i = 0; i < groups[kind].count; i++) {
        const Part *p = &groups[kind].part[i];
        put_sprite(screen_x + (attributes & FLIP_X ? -p->x : p->x), screen_y + (attributes & FLIP_Y ? -p->y : p->y),
                   tile + p->number, attributes ^ p->flip);
    }
}

void draw_sprite(void) { put_sprite(screen_x, screen_y, tile, attributes); }

ENTRY(f_7_F582, .keeps = X | Y) { rX = new_sprites_size; draw_sprite(); }
ENTRY(f_7_F59F, .keeps = X | Y) { rX = new_sprites_size; draw_group(MIRRORED_2); }
ENTRY(f_7_F5E0, .keeps = X | Y) { rX = new_sprites_size; draw_group(WIDE_2); }
ENTRY(f_7_F672, .keeps = X | Y) { rX = new_sprites_size; draw_group(WIDE_3); }
ENTRY(f_7_F6C3, .keeps = X | Y) { rX = new_sprites_size; draw_group(SQUARE); }
ENTRY(f_7_F745, .keeps = X | Y) { rX = new_sprites_size; draw_group(WIDE_4); }
ENTRY(f_7_F98A, .keeps = Y) { draw_group(rA); }
ALSO(f_7_F9B5)

/* ---- shapes ---- */
/* A shape is a list of parts. Each moves the place by dx, dy, and then shows
 *   dx, dy, kind, tile                 one sprite
 *   dx, dy, kind | GROUP, tile, group  several
 *   dx, dy, kind | SHAPE, address      another shape, which moves the place, too
 *   dx, dy, kind | NOTHING, -
 * b0-1 of kind change the palette, b6-7 turn the part around. */
enum { SHAPE = 0x04, NOTHING = 0x08, GROUP = 0x0C, LAST = 0x10, TURNS = 0xC0, PALETTE = 0x03 };
#define ROOM_LEFT 0x40          /* bytes that may be in use before a part */

static void draw_parts(u16 at) {
    for (;;) {
        if (new_sprites_size >= ROOM_LEFT) sprites_to_list();
        u8 dx = rd(at), dy = rd(at + 1), kind = rd(at + 2);
        screen_x += attributes & FLIP_X ? -dx : dx;
        screen_y += attributes & FLIP_Y ? -dy : dy;
        tile = rd(at + 3);
        u8 attr = (attributes & (TURNS | PALETTE)) ^ kind;
        int size = 4;
        switch (kind & 0x0C) {
        case 0:
            put_sprite(screen_x, screen_y, tile, attr);
            break;
        case SHAPE:
            attributes ^= kind & (TURNS | PALETTE);
            draw_parts(word(at + 3));
            attributes ^= kind & TURNS;         /* the palette stays */
            size = 5;
            break;
        case GROUP: {
            u8 old = attributes;
            attributes = attr;
            draw_group(rd(at + 4));
            attributes = old;
            size = 5;
        }
        }
        if (kind & LAST) return;
        at += size;
    }
}

/* number: in the table at source */
void draw_shape_of(u8 number) {
    u16 at = word(source + number * 2);
    if (self.blink) attributes = (attributes & 0xFC) | (time & 3);
    draw_parts(at);
    source = 0;
}

void draw_shape(u8 number) {
    enum { SMALL_SPRITES = 0x30, HIGH_SPRITES = 0x1A };         /* bank << 4 | table */
    find_table(ppuctrl & CTRL_HIGH_SPRITES ? HIGH_SPRITES : SMALL_SPRITES, 0x7A);
    draw_shape_of(number);
    map_bank(object_bank);
}

ENTRY(f_7_F8F7) { draw_shape_of(rA); }
ENTRY(f_7_F8DF) { draw_shape(rA); }

/* ---- where is the object? ---- */
/* The place on the screen is the top left corner of an 8x8 or 8x16 sprite in the middle of it. */
static u8 half_height(void) { return ppuctrl & CTRL_HIGH_SPRITES ? 9 : 5; }

/* Sets screen_x and screen_y. An object that is only partly in the picture does not
 * count: sprites cannot be cut off at the edge. (In the wide picture they can.) */
int find_on_screen(void) {
    hook_visible();
    u16 dx = (u16)(self.x - camera_x) >> 4, dy = (u16)(self.y - camera_y) >> 4;
    screen_x = dx;
    screen_y = dy;
    rA = (dx | dy) >> 8;
    hook_visible_high();
    int visible = !(rA & 7);
    if (visible) {
        fC = (u8)(screen_x + object_width / 2) >= object_width;
        hook_visible_edge();
        visible = fC;
        int half = object_height / 2, top = screen_y - half;
        fC = half && top >= 0;
        rA = top;
        hook_visible_rows();
        visible = visible && fC && rA >= 12 && rA + object_height < 228;
    }
    screen_x -= 4;
    screen_y -= half_height();
    return visible;
}

int visible(u8 width, u8 height) {
    object_width = width;
    object_height = height;
    return find_on_screen();
}

/* callers checked: none uses the temporary */
ENTRY(f_7_F7F9, .keeps = A | X | Y | ZERO | NEGATIVE, .scratch = {0x100}) {
    rA = find_on_screen() ? 0 : 0xFF;
    NZ(rA);
}
ALSO(f_7_F8A5)

/* the reverse: the object goes to a place on the screen */
void place_from_screen(void) {
    self.x = camera_x + (u8)(screen_x + 4) * 16;
    self.y = camera_y + (u8)(screen_y + half_height()) * 16;
}

ENTRY(f_7_C11A) { place_from_screen(); }
ALSO(f_7_F8C2)

/* ---- text ---- */
static void draw_letter(u8 letter) {
    tile = letter;
    draw_sprite();
    screen_x += 8;
}

static void draw_hex_digit(u8 n) { draw_letter(n < 10 ? '0' + n : 'A' + n - 10); }

ENTRY(f_7_FA25, .keeps = Y) { draw_hex_digit(rA & 15); }
void draw_hex(u8 n) { draw_hex_digit(n >> 4); draw_hex_digit(n & 15); }
ENTRY(f_7_FA1C, .keeps = Y) { draw_hex(rA); }

/* up to a 0; source then points behind it */
void draw_text(void) {
    u8 n = 0;
    for (u8 c; (c = rd(source + n)); n++) draw_letter(c);
    source += rY = n + 1;
}

ENTRY(f_7_FA3E, .keeps = Y) { draw_text(); }
