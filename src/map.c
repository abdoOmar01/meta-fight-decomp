/* The map of an area: unpacking it from the ROM and drawing it. */
#include "game.h"
#include "funcs.h"

/* ---- unpacking ---- */
/* 32 x 32 parts; a part is 2 x 2 quads, a quad 2 x 2 pairs, a pair 2 x 2 tiles.
 * (A pair is what the rest of the code calls a block: it has an attribute.)
 * Positions here are in tiles, 256 x 256 per area. */
static struct { u16 kinds, tiles, pairs, quads, parts; } map;
#define AREA_HEADERS 0xC93C     /* bank << 4 | table; the first entry is the palette */

static void open_map(void) {
    find_table(rd(AREA_HEADERS + area), 0x00);
    u16 at = ram[0] | ram[1] << 8;
    map.kinds = word(at + 2);
    map.tiles = word(at + 4);
    map.pairs = word(at + 6);
    map.quads = word(at + 8);
    map.parts = word(at + 10);
}

/* one of the four things that n consists of */
static u8 part_of(u16 table, u8 n, u8 x, u8 y, int bit) { return rd(table + n * 4 + (y >> bit & 1) * 2 + (x >> bit & 1)); }

static u8 block_at(u8 x, u8 y) {
    u8 part = rd(map.parts + (y >> 3) * 32 + (x >> 3));
    return part_of(map.pairs, part_of(map.quads, part, x, y, 2), x, y, 1);
}

/* ---- special blocks ---- */
/* Those that come into the picture are noted, up to 4 at a time. */
enum { SPECIAL = 0x20, MOST_SPECIAL = 4 };

static void note_special(u8 attr, u8 x, u8 y) {
    if (!(attr & SPECIAL) || (x | y) & 1 || special_count == MOST_SPECIAL) return;
    special_attributes[special_count] = attr;
    special_x[special_count] = x;
    special_y[special_count] = y;
    special_count++;
}

/* ---- rows and columns ---- */
#define COLUMNS 64              /* tiles in both name tables */
#define ROWS 30
typedef struct {
    u8 column, row;             /* tile of the name tables */
    u8 x, y;                    /* ...of the map */
    u8 ring;                    /* its block in the ring */
} Place;

#define PALETTE_ROW 0x100       /* a QUEUE_ROW of palettes */
static void start_command(int kind, u8 x, u8 y) {
    name_x = x;
    name_y = y;
    if (kind == QUEUE_ROW || kind == QUEUE_COLUMN) locate_name();
    else locate_attribute();
    queue_begin(kind);
}

/* the wide picture knows blocks that were shot away, see runtime/wide.c */
static void draw_tile(const Place *p, int with_attribute) {
    ram[0x0A] = p->x;
    ram[0x0B] = p->y;
    u8 block = block_at(p->x, p->y);
    if (with_attribute) {
        rA = rd(map.kinds + block);
        hook_row_kind();
        blocks[p->ring] = rA;
        note_special(rA, p->x, p->y);
    }
    rA = part_of(map.tiles, block, p->x, p->y, 0);
    hook_row_tile();
    queue_byte(rA);
}

static void draw_row(Place p) {
    start_command(QUEUE_ROW, p.column, p.row);
    for (int left = 33; ; ) {
        draw_tile(&p, 1);
        if (!--left) break;
        p.x++;
        if (!(++p.column & 1)) p.ring++;
        if (!(p.column & 31)) {
            queue_end();
            p.column %= COLUMNS;
            start_command(QUEUE_ROW, p.column, p.row);
        }
    }
    queue_end();
}

static void draw_column(Place p) {
    int half = p.row & 1;    /* the last tile then belongs to a block that is not in the ring */
    start_command(QUEUE_COLUMN, p.column, p.row);
    for (int left = ROWS; ; ) {
        draw_tile(&p, !(left == 1 && half));
        if (!--left) break;
        p.y++;
        if (!(++p.row & 1)) p.ring += ROW;
        if (p.row >= ROWS) {
            p.row = 0;
            queue_end();
            start_command(QUEUE_COLUMN, p.column, 0);
        }
    }
    queue_end();
}

/* ---- palettes ---- */
/* One byte for 2 x 2 blocks. */
enum { TOP, RIGHT, BOTTOM, LEFT };      /* the side of the picture that is drawn */

static u8 palettes(u8 a, u8 b, u8 c, u8 d) {
    return (blocks[a] & 3) | (blocks[b] & 3) << 2 | (blocks[c] & 3) << 4 | (blocks[d] & 3) << 6;
}

/* Half of the byte can belong to the other edge of the picture, 15 rows (= 255 blocks)
 * further in the ring. */
static u8 palettes_in_row(u8 at, int side, int lower_half) {
    if (side == TOP && lower_half) return palettes(at - 1, at, at + ROW, at + ROW + 1);
    if (side == BOTTOM && !lower_half) return palettes(at, at + 1, at + ROW + 1, at + ROW + 2);
    return palettes(at, at + 1, at + ROW, at + ROW + 1);
}

static void draw_row_palettes(Place p, int side) {
    int lower_half = p.row >> 1 & 1;
    if (lower_half) p.ring -= ROW;
    if (p.column & 2) p.ring--;
    start_command(PALETTE_ROW, p.column, p.row);
    for (int left = 9; ; ) {
        queue_byte(palettes_in_row(p.ring, side, lower_half));
        if (!--left) break;
        p.ring += 2;
        p.column += 4;
        if (!(p.column & 0x1C)) {
            queue_end();
            p.column %= COLUMNS;
            start_command(PALETTE_ROW, p.column, p.row);
        }
    }
    queue_end();
}

/* from the top of the name table down; the picture begins somewhere in it */
static void draw_column_palettes(Place p) {
    u8 at = p.ring - 1 - (p.row >> 1) * ROW - (p.column >> 1 & 1);
    start_command(QUEUE_ATTRIBUTES, p.column, 0);
    for (int row = 0; row < 32; row += 4) {
        u8 pair[2];
        for (int i = 0; i < 2; i++) {
            if (!(((row + 2 * i) ^ p.row) & 0x1E)) at++;
            pair[i] = at;
            at += ROW;
        }
        queue_byte(palettes(pair[0], pair[0] + 1, pair[1], pair[1] + 1));
    }
    queue_end();
}

/* ---- scrolling ---- */
/* One row or column per frame comes in where the camera goes. */
static Place edge(int side) {
    static const u8 right[4] = {0, 32, 0, 0}, down[4] = {0, 0, 29, 0};
    static const u8 ring[2][4] = {{0, 16, 14 * ROW, 0}, {0, 16, 15 * ROW, 0}};
    name_camera_x %= COLUMNS;
    name_camera_y = wrap_row(name_camera_y, name_camera_y >> 7);
    drawn_side = side;
    return (Place){(name_camera_x + right[side]) % COLUMNS, wrap_row(name_camera_y + down[side], 0),
                   drawn_column + right[side], drawn_row + down[side], drawn_ring + ring[name_camera_y & 1][side]};
}

/* the original keeps its place in the unpacked data here; nothing else uses it */
#define MAP_TEMPS 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38

/* callers checked: only the main loop and the editor */
ENTRY(f_7_D75D, .scratch = {TEMPS, MAP_TEMPS}) {
    special_count = 0;
    drawn_x = camera_x;
    s8 way = (u8)(camera_x >> 7) - drawn_column;
    if (way) {
        int step = way < 0 ? -1 : 1;
        name_camera_x += step;
        drawn_column += step;
        if ((name_camera_x & 1) == (way < 0)) drawn_ring += step;
        Place p = edge(way < 0 ? LEFT : RIGHT);
        open_map();
        draw_column(p);
        draw_column_palettes(p);
        return;
    }
    drawn_y = camera_y;
    way = (u8)((u16)(camera_y + 0x40) >> 7) - drawn_row;
    if (!way) return;
    int step = way < 0 ? -1 : 1;
    name_camera_y += step;
    drawn_row += step;
    if ((name_camera_y & 1) == (way < 0)) drawn_ring += step * ROW;
    Place p = edge(way < 0 ? TOP : BOTTOM);
    open_map();
    draw_row(p);
    draw_row_palettes(p, drawn_side);
}
ALSO(f_7_D7E2, f_7_D838, f_7_D84F, f_7_D866, f_7_D889, f_7_D8AD, f_7_D8CF, f_7_D8EF, f_7_D99E, f_7_DA72)
ALSO(f_7_DB07, f_7_DB21, f_7_DB2B, f_7_DB8C, f_7_DBAE, f_7_DBB7)

/* the whole picture, while the screen is off */
/* callers checked: only the main loop */
ENTRY(f_7_DBD6, .scratch = {TEMPS, MAP_TEMPS}) {
    hook_room_entered();
    drawn_side = RIGHT;
    drawn_column = camera_x >> 7;
    drawn_row = camera_y >> 7;
    name_camera_x = drawn_column & 1;
    name_camera_y = drawn_row & 1;
    drawn_ring = ring_start = scroll_page = 0;
    ppuctrl &= 0xFE;
    camera_pixel_x = camera_x >> 4;
    camera_pixel_y = camera_y >> 4;
    scroll_x = camera_pixel_x & 15;
    scroll_y = camera_pixel_y & 15;
    Place p = {name_camera_x, name_camera_y, drawn_column, drawn_row, 0};
    open_map();
    for (int left = ROWS; left; left--) {
        draw_row(p);
        if (left > 1) draw_row_palettes(p, drawn_side);
        run_vram_queue();
        p.y++;
        if (++p.row >= ROWS) p.row = 0;
        if (!(p.row & 1)) p.ring += ROW;
    }
}
