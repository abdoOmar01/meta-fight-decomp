/* The camera, the walls between rooms, and the blocks around the picture. */
#include "game.h"
#include "funcs.h"

/* ---- walls ---- */
/* An area has 8 x 8 screens. Bit 7 - x of byte y: there is a wall above this
 * screen; the same 8 bytes further: at its left side. */
enum { LEFT_WALLS = 8 };
#define WALLS 0xC94C            /* bank << 4 | table, for each area */
#define SCREEN 0x1000           /* 16 blocks */

static int wall(int kind, u8 x, u8 y) { return rd(source + kind + (y & 7)) << (x & 7) & 0x80; }

/* Where a wall crosses the picture, the camera stands still in front of it. */
static void stop_at_walls(void) {
    find_table(rd(WALLS + area), 0x7A);
    camera_x += 0x600;
    camera_y += 0x580;
    u8 x = camera_x >> 12, y = camera_y >> 12;
    if (wall(LEFT_WALLS, camera_x & 0x800 ? x + 1 : x, y)) camera_x = (camera_x & 0x7000) | 0x800;
    x = camera_x >> 12;
    if (wall(0, x, camera_y & 0x800 ? y + 1 : y)) camera_y = (camera_y & 0x7000) | 0x800;
    camera_x = (camera_x - 0x600) & 0xFFF0;
    camera_y = (camera_y - 0x580) & 0xFFF0;
}

ENTRY(f_7_CBED) { stop_at_walls(); }
ALSO(f_7_CC68, f_7_CC6F, f_7_CC72, f_7_CC73, f_7_CC79, f_7_CC7F, f_7_CC8A, f_7_CC9D)

/* ---- scrolling ---- */
static u8 pixels(u16 at) { return at >> 4; }

/* The scroll position follows the camera. The name tables are 512 x 240 pixels. */
#define PICTURE_HEIGHT 0xF0
void scroll_to_camera(void) {
    u8 dx = pixels(camera_x) - camera_pixel_x, dy = pixels(camera_y) - camera_pixel_y;
    camera_pixel_x += dx;
    camera_pixel_y += dy;
    int x = scroll_x + (s8)dx;
    scroll_x = x;
    if (x < 0 || x > 0xFF) scroll_page ^= 1;
    scroll_y += dy;
    if (scroll_y >= PICTURE_HEIGHT) scroll_y += dy & 0x80 ? -0x10 : 0x10;
}

ENTRY(f_7_D067, .keeps = X | Y, .scratch = {0x100}) {
    camera_pixel_x = pixels(camera_x);
    camera_pixel_y = pixels(camera_y);
    rX = 0;
}
ALSO(f_7_D07E)

ENTRY(f_7_D087, .keeps = X | Y, .scratch = {0x100, 0x02, 0x03}) { scroll_to_camera(); rX = 0; }

/* The attributes of 17 x 15 blocks lie in a ring of 256 bytes, row after row. When the
 * camera goes on by a block, only the start of the ring moves. */
static s8 blocks_moved(u8 from, u8 to) { return (s8)((to - from) << 1) >> 1; }

static void settle_camera(u8 old_x, u8 old_y) {
    if (!(game_mode & MODE_EDITOR)) stop_at_walls();
    ring_start += blocks_moved(old_x, camera_x >> 8) + ROW * blocks_moved(old_y, camera_y >> 8);
    scroll_to_camera();
    map_bank(object_bank);
}

#define CAMERA_TEMPS 0x100, 0x01, 0x02, 0x03
ENTRY(f_7_CBB5, .scratch = {CAMERA_TEMPS}) { settle_camera(ram[0], ram[1]); }

/* the object is in the middle */
void centre_camera(void) {
    u8 old_x = camera_x >> 8, old_y = camera_y >> 8;
    camera_x = self.x - 0x800;
    camera_y = self.y - 0x780;
    settle_camera(old_x, old_y);
}

ENTRY(f_7_CB34, .scratch = {CAMERA_TEMPS}) { centre_camera(); }

/* the object may move 7-9 blocks from the left edge and 5-10 from the top */
void follow_camera(void) {
    u8 old_x = camera_x >> 8, old_y = camera_y >> 8;
    u8 x = (u16)(self.x - camera_x) >> 8 & 0x7F, y = (u16)(self.y - camera_y) >> 8 & 0x7F;
    if (x >= 9) camera_x = self.x - 0x900;
    else if (x < 7) camera_x = self.x - 0x700;
    if (y >= 10) camera_y = self.y - 0xA00;
    else if (y < 5) camera_y = self.y - 0x500;
    settle_camera(old_x, old_y);
}

ENTRY(f_7_CB5F, .scratch = {CAMERA_TEMPS}) { follow_camera(); }

/* ---- going through a door ---- */
/* The camera glides to where it rests on the object's screen. -> it is still moving */
enum { GLIDE = 0x40, REST_X = 2, REST_Y = 2 };

static u8 rest(u16 at, int offset) { return (((at >> 8) - offset) & 0x70) + offset; }

static int glide_y(void) {
    u8 way = (rest(self.y, REST_Y) - (camera_y >> 8)) << 1;
    int up = way & 0x80;
    if (!way) {
        camera_y = (camera_y & 0xFF00) | ((camera_y + 0x20) & 0xC0);
        if ((camera_y & 0xFF) == 0x80) return 0;
        up = camera_y & 0x80;
    }
    u8 old = camera_y >> 8;
    camera_y += up ? -GLIDE : GLIDE;
    ring_start += ROW * (s8)((camera_y >> 8) - old);
    return 1;
}

static int glide_x(void) {
    u8 way = (rest(self.x, REST_X) - (camera_x >> 8)) << 1;
    int left = way & 0x80;
    if (!way) {
        camera_x = (camera_x & 0xFF00) | ((camera_x + 0x20) & 0xC0);
        if (!(camera_x & 0xFF)) return 0;
        left = 1;
    }
    u8 old = camera_x >> 8;
    camera_x += left ? -GLIDE : GLIDE;
    ring_start += (s8)((camera_x >> 8) - old);
    return 1;
}

int glide(void) {
    int moving = glide_y();
    return glide_x() | moving;
}

ENTRY(f_7_CCA8, .keeps = A | X | Y | ZERO) { rA = glide() ? 0xFF : 0; NZ(rA); }
ALSO(f_7_CCB3, f_7_CCF1)

/* ---- blocks ---- */
/* Attributes of a block: b0-1 palette, b7 solid. For what one can walk through: */
enum { SOLID = 0x80, SOLID_SPECIAL = 0xC0 };

/* where is the object's block in the ring? */
u8 block_index(void) {
    u8 column = ((self.x >> 8) - (camera_x >> 8)) & 0x1F, row = ((self.y >> 8) - (camera_y >> 8)) & 0x0F;
    rA = row * ROW + column + ring_start;
    hook_ring_index();
    return rA;
}

ENTRY(f_7_D193, .keeps = A | X | Y) { self.block = block_index(); }

ENTRY(f_7_D185, .keeps = A | X | Y | ZERO | NEGATIVE) { rA = blocks[rX = self.block]; NZ(rA); }

/* the one at a distance of A */
ENTRY(f_7_D18B, .keeps = A | X | Y | ZERO | NEGATIVE) { rA = blocks[rX = self.block + rA]; NZ(rA); }

/* the object's block becomes another one; source: what it looks like */
void change_block(u8 attr) {
    rA = attr;
    hook_block_changes();
    blocks[self.block] = rA;
    locate_object();
    name_x &= 0xFE;
    name_y &= 0xFE;
    draw_tiles();
}

#define EMPTY_BLOCK 0xCDDA      /* address of its tiles */
void remove_block(void) {
    source = word(EMPTY_BLOCK);
    change_block(0);
}

#define DRAW_TEMPS 0x100, 0x01, 0x02, 0x03
ENTRY(f_7_CDA0, .scratch = {DRAW_TEMPS}) { change_block(rA); }
ENTRY(f_7_CDB7, .scratch = {DRAW_TEMPS}) { remove_block(); }
void clear_block(void) { if (blocks[self.block] & SOLID) remove_block(); }
ENTRY(f_7_CDE1, .scratch = {DRAW_TEMPS}) { clear_block(); }

/* Tests of an attribute in A: 0 = yes, $FF = no */
static void answer(int yes) { rA = yes ? 0 : 0xFF; NZ(rA); }
#define PASSABLE(attr) ((attr) < SOLID_SPECIAL)

int is_door(u8 attr) { return PASSABLE(attr) && attr & 0x08; }
int is_door_below(u8 attr) { return PASSABLE(attr) && (attr & 0x0C) == 0x08; }
int is_cover(u8 attr) { return PASSABLE(attr) && (attr & 0x3C) == 0x04; }
int is_ladder(u8 attr) { return PASSABLE(attr) && attr & 0x20; }


ENTRY(f_7_D112, .keeps = A | X | Y | ZERO | NEGATIVE) { answer(is_door(rA)); }
ENTRY(f_7_D120, .keeps = A | X | Y | ZERO | NEGATIVE) { answer(is_door_below(rA)); }
ENTRY(f_7_D15D, .keeps = A | X | Y | ZERO | NEGATIVE) { answer(is_ladder(rA)); }
ENTRY(f_7_C072, .keeps = A | X | Y | ZERO | NEGATIVE) { answer(is_cover(rA)); }
ENTRY(f_7_C06C, .keeps = A | X | Y | ZERO | NEGATIVE) { answer(!PASSABLE(rA)); }
ENTRY(f_7_C078, .keeps = A | X | Y | ZERO | NEGATIVE) { answer((rA & 0x14) == 0x14); }

/* water; in some of it one dies at once, except in area 5 */
int in_water(u8 attr) {
    int deadly = attr & 0x04;
    if (!(attr & 0x10) || (deadly && area == 5)) return 0;
    if (deadly) self.health = 0;
    return 1;
}

ENTRY(f_7_D130, .keeps = A | X | Y | ZERO | NEGATIVE) {
    int water = in_water(rA);
    rX = water && rA & 0x04 ? 0 : 0xFF;
    answer(water);
}

/* ---- start ---- */
#define START_PLACES 0xC973     /* column and row for each area */
void go_to_start(void) {
    u16 at = START_PLACES + (area & 15) * 2;
    self.x = rd(at) << 8 | 0x80;
    self.y = rd(at + 1) << 8 | 0x80;
}

ENTRY(f_7_C95C) { go_to_start(); }
