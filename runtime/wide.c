/* Smooth and wide pictures.
 *
 * The original 256x240 picture is still produced exactly. In a room, a new one
 * is put together from the map in the ROM and from the sprites as the game
 * wanted them: with their full positions, before it drops what does not fit on
 * the NES screen. Every other screen is continued sideways.
 *
 * The map (see tools/rooms.py): 16 areas of 128x128 blocks of 16x16 pixels, in
 * 8x8 screens with or without a wall between them. What is behind a wall is
 * never shown; tools/scenery.py made up something else for there.
 *
 * Positions are pixels. The world is a ring of 2048x2048 of them. "at" is the
 * distance from the left edge of the wide picture to that of the original one.
 */
#include <stdlib.h>
#include <string.h>
#include "nes.h"
#include "runtime.h"
#include "wide.h"
#include "funcs.h"
#include "decomp.h"

int wide_width = NES_W;
uint32_t wide_fb[WIDE_MAX * NES_H];
int wide_in_room;
int wide_no_sprites;
FILE *wide_sprite_log;
long wide_checked, wide_mismatched;
long wide_frames, wide_late;    /* pictures of rooms; those for which the game was not done in time */

/* game variables */
#define FRAMES 0x11
#define AREA 0x14
#define CAMERA_X 0x1C           /* 1/256 blocks, 7 bits of blocks */
#define CAMERA_Y 0x1E
#define TILE_X 0x0A             /* place in the map, in tiles, while a row or column is being drawn */
#define TILE_Y 0x0B
#define SHAPE 0x7A              /* pointer */
#define NAME_CAMERA_X 0x22      /* column of the name tables where the picture begins, in tiles */
#define NAME_X 0xC7             /* ...where something is drawn */
#define RING_START 0x3A         /* of the block attributes at $0500: index of the upper left one */
#define SPRITES 0x3C            /* bytes waiting at $0600 */
#define SPRITE_X 0x3E
#define SPRITE_Y 0x3F
#define WIDTH 0x40              /* of the object */
#define HEIGHT 0x41
#define TYPE 0x46               /* the object that is being moved */
#define POS_X 0x48
#define POS_Y 0x4A
#define RING_INDEX 0x4E
#define SLOT 0x57
#define MODE 0xC5               /* b0 editor, b1 fight with a boss */
#define KILLED 0xC6
#define NEXT_ENTRY 0x8E         /* of the area's list */
#define LIST_INDEX 0xF8         /* per slot: its number in the area's list */
#define OBJECTS 0x400           /* 18 of 14 bytes */
#define OBJECT_SIZE 14
#define RING 0x500
#define PLACEHOLDER 2           /* type: becomes what it is when it comes into the picture */

#define WORLD 2048
#define SCREEN 256
/* The screens of 16x16 blocks begin 2 blocks after the multiples of 16; the
 * camera stops half a block lower, as it shows only 15 rows. */
#define SCREENS_X 32
#define SCREENS_Y 40

static int ram16(int a) { return ram[a] | ram[a + 1] << 8; }
static int wrap(int d) { return ((d + WORLD / 2) & (WORLD - 1)) - WORLD / 2; }
static int camera_x(void) { return ram16(CAMERA_X) >> 4 & (WORLD - 1); }
static int camera_y(void) { return ram16(CAMERA_Y) >> 4 & (WORLD - 1); }
static int widened(void) { return wide_width > NES_W && !suspended && !(ram[MODE] & 3); }

/* ---- the map ---- */
static struct {
    int area;                   /* + 1 */
    const uint8_t *walls, *kinds, *tiles;
    uint8_t block[128][128];
} map;

/* a list of pointers is at the beginning of each bank: bank << 4 | number */
static const uint8_t *listed(uint8_t code) {
    const uint8_t *bank = prg_rom + (code >> 4) * 0x4000, *p = bank + (code & 15) * 2;
    return bank + ((p[0] | p[1] << 8) - 0x8000);
}

static void load_map(void) {
    int area = ram[AREA] & 15;
    if (map.area == area + 1) return;
    const uint8_t *code = FIXED_PTR + 0x93C, *bank = prg_rom + (code[area] >> 4) * 0x4000, *head = listed(code[area]);
    const uint8_t *part[6];
    for (int i = 0; i < 6; i++) part[i] = bank + ((head[i * 2] | head[i * 2 + 1] << 8) - 0x8000);
    map.area = area + 1;
    map.walls = listed(code[16 + area]);
    map.kinds = part[1];
    map.tiles = part[2];
    if (big_maps[area]) {
        memcpy(map.block, big_maps[area], sizeof map.block);
        return;
    }
    for (int y = 0; y < 128; y++)
        for (int x = 0; x < 128; x++) {
            int n = part[5][(y >> 2) * 32 + (x >> 2)];
            n = part[4][n * 4 + (y >> 1 & 1) * 2 + (x >> 1 & 1)];
            map.block[y][x] = part[3][n * 4 + (y & 1) * 2 + (x & 1)];
        }
}

static int wall_left(int sx, int sy) { return map.walls[8 + (sy & 7)] >> (7 - (sx & 7)) & 1; }

/* Blocks that were shot away. The original forgets them as soon as they leave
 * the picture; we do when they leave the wide one. */
typedef struct { uint8_t x, y, kind, tile[4]; } change_t;
static change_t changes[1024];         /* more than fit into the widest picture */
static int change_count;
static uint16_t change_at[128][128];    /* number + 1 */

static const change_t *changed(int bx, int by) {
    int n = change_at[by & 127][bx & 127];
    return n ? &changes[n - 1] : NULL;
}
static void drop_changes(void) {
    change_count = 0;
    memset(change_at, 0, sizeof change_at);
}
static uint8_t kind_of(int bx, int by) {
    const change_t *c = changed(bx, by);
    return c ? c->kind : map.kinds[map.block[by & 127][bx & 127]];
}

/* ---- what of the map is shown ---- */
/* The screens the original picture shows are x0..x1 of the row; from there on,
 * the row goes on up to the next walls. -> its edges, seen from the camera */
typedef struct { int left, right, first, last; } row_t;
#define FARTHEST 4              /* screens */

static row_t row_from(int offset, int x0, int x1, int sy) {
    row_t r = {offset, offset + (x1 - x0 + 1) * SCREEN, x0, x1};
    for (int i = 0; i < FARTHEST && !wall_left(r.first, sy); i++) { r.first--; r.left -= SCREEN; }
    for (int i = 0; i < FARTHEST && !wall_left(r.last + 1, sy); i++) { r.last++; r.right += SCREEN; }
    return r;
}

static row_t row_at(int cam_x, int sy) {
    int x = (cam_x - SCREENS_X) & (WORLD - 1);
    return row_from(-(x & 255), x >> 8, (x & 255) ? (x >> 8) + 1 : x >> 8, sy);
}

/* The wide picture stays inside the room, or stands still if that is narrower.
 * Between two screens it slides from the one's place to the other's. */
static int place(int cam_x, int cam_y) {
    int x = (cam_x - SCREENS_X) & (WORLD - 1), y = (cam_y - SCREENS_Y) & (WORLD - 1);
    int fx = x & 255, fy = y & 255, margin = (wide_width - NES_W) / 2, sum = 0;
    if (wide_width <= NES_W) return 0;
    for (int i = 0; i < 4; i++) {
        int right = i & 1, below = i >> 1, weight = (right ? fx : 256 - fx) * (below ? fy : 256 - fy);
        if (!weight) continue;
        int s = (x >> 8) + right;
        row_t r = row_from((right ? SCREEN : 0) - fx, s, s, (y >> 8) + below);
        int left = -margin;
        if (r.right - r.left <= wide_width) left = r.left - (wide_width - (r.right - r.left)) / 2;
        else {
            if (left > r.right - wide_width) left = r.right - wide_width;
            if (left < r.left) left = r.left;
        }
        sum += -left * weight;
    }
    return (sum + 32768) >> 16;
}
static int place_now(void) { return place(camera_x(), camera_y()); }

static int row_of(int y) { return ((y - SCREENS_X) & (WORLD - 1)) >> 8; }

/* is this place, seen from the camera, in the wide picture and not behind a wall? */
static int in_view(int left, int right, int world_y) {
    int at = place_now();
    row_t r = row_at(camera_x(), row_of(world_y));
    return right > -at && left < wide_width - at && right > r.left && left < r.right;
}

/* made up by tools/scenery.py: [area][screen], NULL or 2 sides of 12 columns, nearest first, of 16 blocks */
extern const uint8_t *const scenery[16][64];
#define SCENERY_COLUMNS 12

static int floor_div(int a, int b) { return a >= 0 ? a / b : -((b - 1 - a) / b); }

/* palette indexes; cam = world pixel at the upper left corner of the original picture */
static void draw_room(uint8_t *out, int cam_x, int cam_y, int at) {
    const ppu_frame_t *f = ppu_frame();
    for (int y = 0; y < NES_H; ) {
        int wy = (cam_y + y) & (WORLD - 1), by = wy >> 4, sy = row_of(wy);
        row_t r = row_at(cam_x, sy);
        int lines = 16 - (wy & 15);
        if (lines > NES_H - y) lines = NES_H - y;
        for (int bx = floor_div(cam_x - at, 16); bx * 16 < cam_x - at + wide_width; bx++) {
            int dx = bx * 16 - cam_x, side = dx < r.left ? 0 : dx >= r.right ? 1 : -1;
            const uint8_t *tiles;
            int b, palette;
            const change_t *c = side < 0 ? changed(bx, by) : NULL;
            b = map.block[by][bx & 127];
            if (side >= 0) {
                const uint8_t *s = scenery[map.area - 1][(sy & 7) * 8 + ((side ? r.last : r.first) & 7)];
                int n = side ? (dx - r.right) >> 4 : (r.left - 1 - dx) >> 4;
                if (n >= SCENERY_COLUMNS) n = SCENERY_COLUMNS * 2 - 1 - n;
                if (n < 0) n = 0;
                if (s) b = s[(side * SCENERY_COLUMNS + n) * 16 + ((by - 2) & 15)];
                else b = map.block[by][(cam_x + (side ? r.right - 16 : r.left)) >> 4 & 127];
            }
            tiles = c ? c->tile : map.tiles + b * 4;
            palette = (c ? c->kind : map.kinds[b]) & 3;
            for (int k = 0; k < lines; k++) {
                int row = (wy + k) & 15, table = (f->line_ctrl[y + k] & 0x10) << 8;
                uint8_t *line = out + (y + k) * wide_width;
                for (int half = 0; half < 2; half++) {
                    int a = table | tiles[(row >> 3) * 2 + half] << 4 | (row & 7);
                    const uint8_t *t = f->line_chr[y + k][a >> 10] + (a & 0x3FF);
                    for (int i = 0; i < 8; i++) {
                        int x = dx + at + half * 8 + i, p = (t[0] >> (7 - i) & 1) | (t[8] >> (7 - i) & 1) << 1;
                        if (x >= 0 && x < wide_width) line[x] = p ? palette << 2 | p : 0;
                    }
                }
            }
        }
        y += lines;
    }
}

/* ---- sprites ---- */
/* The game collects the sprites of an object at $0600 and copies them to the
 * list at $0200, forwards on one frame and backwards on the next, so that on a
 * crowded line each is missing only half of the time. We keep all of them, and
 * always in the same order. */
typedef struct {
    int16_t x, y;               /* in the original picture; y = first line */
    uint8_t tile, attr, object;
    uint8_t gauge;              /* x counts from the left edge of the wide picture */
    uint8_t behind_wall;        /* of an object that came from there: the part outside the room is not seen */
} sprite_t;
#define MAX_SPRITES 512
#define NO_OBJECT 18
typedef struct { int count; sprite_t s[MAX_SPRITES]; } list_t;
static list_t making, shown;

static int object_x, object_y;  /* the full values of SPRITE_X, SPRITE_Y as the game set them for this object */
static int object_known;
static int in_gauge;
static struct { int from, x, y; } marks[8];        /* an object can be drawn from more than one place */
static int mark_count;
#define ANY_TYPE 0xFF
static uint8_t from_edge[18];   /* type of an object that came in at the edge; ANY_TYPE = just created */

/* the full value of a coordinate near the present object */
static int full_x(uint8_t x) { return object_known ? object_x + (int8_t)(x - (uint8_t)object_x) : x; }
static int full_y(uint8_t y) { return object_known ? object_y + (int8_t)(y - (uint8_t)object_y) : y; }

static void to_list(void) {
    int m = 0, known = object_known || mark_count, slot = ram[SLOT];
    if (slot < 18 && from_edge[slot] == ANY_TYPE) from_edge[slot] = ram[TYPE];
    int from_wall = slot < 18 && ram[TYPE] && from_edge[slot] == ram[TYPE];
    for (int i = 0; i < ram[SPRITES]; i += 4) {
        const uint8_t *o = ram + 0x600 + i;
        while (m + 1 < mark_count && marks[m + 1].from <= i) m++;
        int x = o[3], y = o[0];
        if (known && mark_count) {
            x = marks[m].x + (int8_t)(x - (uint8_t)marks[m].x);
            y = marks[m].y + (int8_t)(y - (uint8_t)marks[m].y);
        }
        if (y <= -17 || y >= 0xEF || making.count >= MAX_SPRITES) continue;
        making.s[making.count++] = (sprite_t){x, y + 1, o[1], o[2], in_gauge || !known ? NO_OBJECT : slot, in_gauge, from_wall};
    }
    if (mark_count) { marks[0] = marks[mark_count - 1]; marks[0].from = 0; mark_count = 1; }
}
void hook_sprites_copied(void) { if (!suspended) to_list(); }
void hook_gauge(void) { if (!suspended) { in_gauge = 1; object_known = mark_count = 0; } }

void wide_oam_dma(uint8_t page) {
    shown = making;
    if (shown.count) return;
    for (int i = 0; i < 64; i++) {      /* (after a save state was loaded) */
        const uint8_t *o = ram + page * 256 + i * 4;
        if (o[0] < 0xEF) shown.s[shown.count++] = (sprite_t){o[3], o[0] + 1, o[1], o[2], NO_OBJECT, 0};
    }
}

/* --sprite-log: frame, then for each object slot:type:sprites drawn/sprites the NES would show:
 * how far it is inside the picture,x,y */
static void log_sprites(void) {
    int at = map.area ? place_now() : 0, inside[19], left[19], top[19];
    for (int i = 0; i < 19; i++) inside[i] = -999, left[i] = top[i] = 9999;
    int all[19] = {0}, nes[19] = {0}, line[NES_H + 32] = {0}, height = ram[0xFF] & 0x20 ? 16 : 8;
    for (int k = 0; k < shown.count; k++) {
        const sprite_t *s = &shown.s[k];
        int x = s->x + at, i = s->object, d = x < wide_width - 8 - x ? x : wide_width - 8 - x;
        if (s->y < d) d = s->y;
        if (NES_H - 8 - s->y < d) d = NES_H - 8 - s->y;
        if (d > -8) all[i]++;
        if (d > inside[i]) inside[i] = d;
        if (x < left[i]) left[i] = x;
        if (s->y < top[i]) top[i] = s->y;
    }
    for (int k = 0; k < shown.count && k < 64; k++) {
        const sprite_t *s = &shown.s[(ram[FRAMES] & 1) && shown.count <= 64 ? shown.count - 1 - k : k];
        int hidden = 0;
        for (int r = s->y < 0 ? -s->y : 0; r < height; r++) hidden += line[s->y + r]++ >= 8;
        nes[s->object] += !hidden;
    }
    fprintf(wide_sprite_log, "%ld", frame_no);
    for (int i = 0; i < 18; i++)
        if (ram[OBJECTS + i * OBJECT_SIZE]) fprintf(wide_sprite_log, " %d:%02X:%d/%d:%d,%d,%d", i, ram[OBJECTS + i * OBJECT_SIZE], all[i], nes[i], inside[i], left[i], top[i]);
    fputc('\n', wide_sprite_log);
}

/* bg = background as palette indexes */
static void draw_sprites(const uint8_t *bg, int at, uint32_t (*colors)[32]) {
    const ppu_frame_t *f = ppu_frame();
    static uint8_t taken[WIDE_MAX * NES_H];
    memset(taken, 0, sizeof taken);
    for (int i = -shown.count; i < shown.count; i++) {
        const sprite_t *s = &shown.s[i < 0 ? i + shown.count : i];
        if (s->gauge != (i < 0)) continue;      /* the gauge is in front */
        int left = s->x + (s->gauge ? 0 : at);
        if (left <= -8 || left >= wide_width) continue;
        int from = 0, to_x = wide_width;
        if (s->behind_wall) {
            row_t r = row_at(camera_x(), row_of(camera_y() + s->y + 8));
            if (from < r.left + at) from = r.left + at;
            if (to_x > r.right + at) to_x = r.right + at;
        }
        for (int row = 0; row < 16; row++) {
            int y = s->y + row;
            if (y < 0 || y >= NES_H || !(f->line_mask[y] & 0x10)) continue;
            int height = (f->line_ctrl[y] & 0x20) ? 16 : 8;
            if (row >= height) break;
            int r = (s->attr & 0x80) ? height - 1 - row : row;
            uint16_t a = height == 16 ? (s->tile & 1) << 12 | (s->tile & 0xFE) << 4 | (r & 8) << 1 | (r & 7)
                                      : (f->line_ctrl[y] & 8) << 9 | s->tile << 4 | r;
            const uint8_t *chr = f->line_chr[y][a >> 10];
            uint8_t lo = chr[a & 0x3FF], hi = chr[(a & 0x3FF) + 8];
            if (!(lo | hi)) continue;
            for (int b = 0; b < 8; b++) {
                int x = left + b;
                if (x < from || x >= to_x) continue;
                int bit = (s->attr & 0x40) ? b : 7 - b;
                int p = (lo >> bit & 1) | (hi >> bit & 1) << 1;
                size_t to = (size_t)y * wide_width + x;
                if (!p || taken[to]) continue;
                taken[to] = 1;
                if ((s->attr & 0x20) && bg[to]) continue;
                wide_fb[to] = colors[y][16 + (s->attr & 3) * 4 + p];
            }
        }
    }
}

/* ---- objects outside the original picture ---- */
static int16_t shot_x[6], shot_y[6];    /* player and shots: full values of what the game keeps at $7C, $7F... */

/* $0500 holds the attributes of only the 17x15 blocks around the picture, in a
 * ring. While an object is moved we put there those around the object. */
static uint8_t ring[256];
static int ring_replaced;

static uint8_t ring_index(int bx, int by) {
    int dx = wrap((bx - ram[CAMERA_X + 1]) * 16) >> 4, dy = wrap((by - ram[CAMERA_Y + 1]) * 16) >> 4;
    return ram[RING_START] + dx + dy * 17;
}

static void restore_ring(void) {
    if (!ring_replaced) return;
    ring_replaced = 0;
    memcpy(ram + RING, ring, sizeof ring);
}

void hook_object_begins(void) {
    if (suspended) return;
    restore_ring();
    object_known = mark_count = 0;
    if (!widened() || !ram[SLOT]) return;
    load_map();
    int bx = ram[POS_X + 1] & 127, by = ram[POS_Y + 1] & 127;
    int dx = wrap((bx - ram[CAMERA_X + 1]) * 16) >> 4, dy = wrap((by - ram[CAMERA_Y + 1]) * 16) >> 4;
    if (dx < 1 || dx > 15 || dy < 1 || dy > 13) ram[RING_INDEX] = ring_index(bx, by);
    ring_replaced = 1;
    memcpy(ring, ram + RING, sizeof ring);
    for (int y = -7; y <= 7; y++)
        for (int x = -8; x <= 8; x++) ram[RING + (uint8_t)(ram[RING_INDEX] + x + y * 17)] = kind_of(bx + x, by + y);
}
void hook_object_ends(void) { if (!suspended) restore_ring(); }

/* the game computed an index, A, for the object's place */
void hook_ring_index(void) { if (widened()) rA = ring_index(ram[POS_X + 1] & 127, ram[POS_Y + 1] & 127); }

/* The object's block gets the attribute A; then its tiles are drawn, see 7:F133 */
static int changing;
void hook_block_changes(void) {
    if (!widened()) return;
    int bx = ram[POS_X + 1] & 127, by = ram[POS_Y + 1] & 127;
    load_map();
    int n = change_at[by][bx], palette = kind_of(bx, by) & 3;
    if (!n) {
        if (change_count == (int)(sizeof changes / sizeof *changes)) return;
        n = change_at[by][bx] = ++change_count;
    }
    /* On the NES the colours stay those of the old block until it is scrolled away
     * and back. We leave them for good, so that the whole picture agrees. */
    rA = (rA & ~3) | palette;
    change_t *c = &changes[n - 1];
    *c = (change_t){.x = bx, .y = by, .kind = rA};
    memcpy(c->tile, map.tiles + map.block[by][bx] * 4, 4);
    changing = n;
    int dx = wrap((bx - ram[CAMERA_X + 1]) * 16) >> 4, dy = wrap((by - ram[CAMERA_Y + 1]) * 16) >> 4;
    if (ring_replaced && dx >= 0 && dx <= 16 && dy >= 0 && dy <= 14) ring[ring_index(bx, by)] = rA;
}
void hook_tiles_drawn(void) {
    if (!changing || suspended) return;
    change_t *c = &changes[changing - 1];
    changing = 0;
    uint16_t p = ram16(SHAPE);          /* b7 numbered, columns, rows; first tile or all of them */
    int head = rd(p), columns = head >> 4 & 7, rows = head & 15;
    for (int x = 0; x < 2 && x < columns; x++)
        for (int y = 0; y < 2 && y < rows; y++)
            c->tile[y * 2 + x] = head & 0x80 ? rd(p + 1) + x * 16 + y : rd(p + 1 + x * rows + y);
    /* The video memory has room for 32x15 blocks. What is farther away would be drawn over what
     * is shown, so it goes where nothing is; that is drawn anew when it comes into the picture. */
    int dx = wrap((c->x - ram[CAMERA_X + 1]) * 16) >> 4, dy = wrap((c->y - ram[CAMERA_Y + 1]) * 16) >> 4;
    if (dx < -1 || dx > 17 || dy < 0 || dy > 15) ram[NAME_X] = (ram[NAME_CAMERA_X] + 44) & 0x3E;
}
/* a block comes back into the original picture */
void hook_row_kind(void) {
    const change_t *c = widened() ? changed(ram[TILE_X] >> 1, ram[TILE_Y] >> 1) : NULL;
    if (c) rA = c->kind;
}
void hook_row_tile(void) {
    const change_t *c = widened() ? changed(ram[TILE_X] >> 1, ram[TILE_Y] >> 1) : NULL;
    if (c) rA = c->tile[(ram[TILE_Y] & 1) * 2 + (ram[TILE_X] & 1)];
}

/* Is the object in the picture, and where? Its place there is an 8 bit number. */
static int in_picture;
void hook_visible(void) {
    if (suspended) return;
    int x = (int16_t)((ram16(POS_X) - ram16(CAMERA_X)) << 1) >> 5, half = ram[WIDTH] / 2;
    int y = (int16_t)((ram16(POS_Y) - ram16(CAMERA_Y)) << 1) >> 5, half_y = ram[HEIGHT] / 2;
    object_known = !(ram[MODE] & 3);
    object_x = x - 4;
    object_y = y - (ram[0xFF] & 0x20 ? 9 : 5);
    if (mark_count == 8) mark_count--;
    if (object_known) { marks[mark_count].from = ram[SPRITES]; marks[mark_count].y = object_y; marks[mark_count++].x = object_x; }
    in_picture = widened() && y + half_y > 0 && y - half_y < NES_H && (!ram[SLOT] || in_view(x - half, x + half, ram16(POS_Y) >> 4));
}
/* A = higher bits of the distance, of y or x; 0 = in the picture */
void hook_visible_high(void) {
    if (!widened()) return;
    rA = !in_picture;
}
/* C = not too near to the left or right edge */
void hook_visible_edge(void) { if (widened()) fC = 1; }
/* C, A = its upper edge is in the picture, and where. The original shows an object only when all of it
 * is at least 12 pixels inside, as sprites cannot be cut off at the top; ours can. */
void hook_visible_rows(void) { if (widened()) fC = 1, rA = 12; }

void hook_shot_placed(void) {   /* the object takes its place in the list at $7C */
    if (suspended || ram[SLOT] >= 6) return;
    shot_x[ram[SLOT]] = full_x(ram[SPRITE_X]);
    shot_y[ram[SLOT]] = full_y(ram[SPRITE_Y]);
}
/* A = distance of a shot from the object's left edge; Z or not C = hit */
static void hit(int shot) {
    if (!widened()) return;
    int d = shot_x[shot] - (full_x(ram[SPRITE_X]) - ram[WIDTH] / 2);
    if (d < 0 || d > ram[WIDTH] || abs(shot_y[shot] - full_y(ram[SPRITE_Y])) >= 128) fC = 1, fZ = 0;
}
void hook_hit_shot(void) { if (rX < 18) hit(rX / 3); }
void hook_hit_player(void) { hit(0); }

/* An enemy aims: its place is at $00, that of the player at $02, 8 bits each. */
void hook_aim(void) {
    if (!widened() || (object_x >= 0 && object_x < 256 && object_y >= 0 && object_y < 256)) return;
    ram[0] = (object_x + 256) / 4;
    ram[1] = (object_y + 256) / 4;
    ram[2] = (shot_x[0] + 256) / 4;
    ram[3] = (shot_y[0] + 256) / 4;
}
/* A = distance to the player in pixels, or in 2 pixels, cut to 8 bits */
static void distance(int unit) {
    if (!widened()) return;
    int d = (int16_t)((ram16(OBJECTS + 2) - ram16(POS_X)) << 1) >> (4 + unit);
    if (d >= 256 >> (unit - 1) || d <= -(256 >> (unit - 1))) rA = d < 0 ? 0x81 : 0x7F;
}
void hook_distance(void) { distance(1); }
void hook_distance_2(void) { distance(2); }

/* ---- enemies come and go ---- */
#define FIRST_ENEMY 8
#define SLOTS 18

/* blocks between a place and the wide picture; 99 = behind a wall */
static int far_away(int bx, int by) {
    int at = place_now(), dx = wrap(bx * 16 - camera_x());
    row_t r = row_at(camera_x(), row_of(by * 16));
    if (dx + 16 <= r.left || dx >= r.right) return 99;
    int d = dx < -at ? -at - dx : dx - (wide_width - at);
    return d < 0 ? 0 : d / 16 + 1;
}

/* An enemy that went away comes back only when the place where it begins is no longer seen:
 * otherwise it would appear there out of nothing. For each entry of the list: it was created since then,
 * or there was no room for it. */
static uint8_t came[256];
#define ENEMIES 0x20            /* types in the list from here on are items, gates and bosses: they always come */
void hook_forget(void) { memset(came, 0, sizeof came); }

static int place_is_seen(void) {
    int dy = wrap((ram[POS_Y + 1] & 127) * 16 - camera_y());
    return dy > -32 && dy < NES_H + 16 && far_away(ram[POS_X + 1] & 127, ram[POS_Y + 1] & 127) <= 1;
}

/* C = too far away for the enemy at $49, $4B: first its column alone, then both */
void hook_create_column(void) {
    if (widened()) { load_map(); fC = 0; }
}
void hook_create_row(void) {
    if (!widened()) return;
    int away = far_away(ram[POS_X + 1] & 127, ram[POS_Y + 1] & 127);
    if (!place_is_seen()) came[ram[NEXT_ENTRY]] = 0;
    if (!fC) fC = away > 4 || came[ram[NEXT_ENTRY]];
}
/* An enemy is about to be created. If there is no object left, one that waits farther away goes. */
void hook_create(void) {
    if (!widened()) return;
    came[ram[NEXT_ENTRY]] = ram[TYPE] < ENEMIES;
    int here = far_away(ram[POS_X + 1] & 127, ram[POS_Y + 1] & 127), worst = here + 1, slot = -1;
    for (int i = FIRST_ENEMY; i < SLOTS; i++) {
        const uint8_t *o = ram + OBJECTS + i * OBJECT_SIZE;
        if (!o[0]) return;
        if (o[0] != PLACEHOLDER) continue;
        int d = far_away(o[3] & 127, o[5] & 127);
        if (d > worst) { worst = d; slot = i; }
    }
    if (slot < 0) return;
    ram[OBJECTS + slot * OBJECT_SIZE] = 0;
    ram[LIST_INDEX + slot] = 0xFF;
}
/* When there is none, the original counts the enemy as killed. In a wide picture that would be seen. */
void hook_none_left(void) {
    if (!widened()) return;
    ram[KILLED]--;
    if (!place_is_seen()) came[ram[NEXT_ENTRY]] = 0;
}
void hook_none_left_mark(void) { if (widened()) rA = ram[0x10A + rX]; }

/* Some enemies come in at the edge of the original picture, which is in the middle of ours: they get a
 * place at the edge of the wide one, or behind the wall of the room. o: the object's 14 bytes;
 * inside: how many pixels of it, 16 wide, are seen already (none = it may be removed at once) */
static void put_at_edge(uint8_t *o, int right, int inside) {
    int at = place_now(), y = (o[4] | o[5] << 8) >> 4;
    row_t r = row_at(camera_x(), row_of(y));
    int left_edge = r.left > -at ? r.left : -at, right_edge = r.right < wide_width - at ? r.right : wide_width - at;
    int x = right ? right_edge + 8 - inside : left_edge - 8 + inside;
    x = (ram16(CAMERA_X) + x * 16) & 0xFFFF;
    o[2] = x;
    o[3] = x >> 8;
}
/* a new one at the offset X */
void hook_from_edge(void) {
    if (!widened()) return;
    uint8_t *o = ram + OBJECTS + rX;
    put_at_edge(o, (o[3] - ram[CAMERA_X + 1]) & 8, 2);
    from_edge[rX / OBJECT_SIZE] = ANY_TYPE;
}
/* this one, one block to the left of the picture */
void hook_from_left(void) {
    if (!widened() || ((ram[POS_X + 1] - ram[CAMERA_X + 1]) & 127) != 127) return;
    put_at_edge(ram + TYPE, 0, 0);
    from_edge[ram[SLOT]] = ANY_TYPE;
}
/* this one from above: it is one block below the upper edge */
#define DIVES 0x36
void hook_from_above(void) {
    if (!widened() || ram[TYPE] != DIVES) return;
    int y = ram16(CAMERA_Y) - 6 * 16;
    ram[POS_Y] = y;
    ram[POS_Y + 1] = y >> 8;
}

/* C = the waiting enemy is so far away that it is removed */
void hook_keep_waiting(void) {
    if (widened()) fC = far_away(ram[POS_X + 1] & 127, ram[POS_Y + 1] & 127) > 6;
}

/* ---- the picture ---- */
/* as it was when the picture began */
static struct { int cam_x, cam_y, mode, playing; } now;
static int done;

/* At the end of an interrupt for which the game was ready */
void hook_step(void);                   /* main.c */
void hook_frame(void) {
    if (suspended) return;
    hook_step();
    done = 1;
    if (wide_sprite_log && !(ram[MODE] & 3)) log_sprites();
    object_known = mark_count = 0;
    now.cam_x = camera_x();
    now.cam_y = camera_y();
    now.mode = ram[MODE];
    now.playing = in_gauge;     /* the gauge is drawn in the main loop only */
    making.count = in_gauge = 0;
    if (map.area != (ram[AREA] & 15) + 1) {
        load_map();
        drop_changes();
    }
    int at = place(now.cam_x, now.cam_y);
    for (int i = 0; i < change_count; ) {       /* what has left the picture */
        change_t *c = &changes[i];
        int x = wrap(c->x * 16 - now.cam_x) + at, y = wrap(c->y * 16 - now.cam_y);
        if (x > -32 && x < wide_width + 16 && y > -24 && y < NES_H + 8) { i++; continue; }
        change_at[c->y][c->x] = 0;
        *c = changes[--change_count];
        if (i < change_count) change_at[c->y][c->x] = i + 1;
    }
}
/* a room is drawn as a whole */
void hook_room_entered(void) { if (!suspended) { restore_ring(); drop_changes(); hook_forget(); } }

void wide_nmi_done(void) {
    if (suspended) return;
    if (wide_in_room) { wide_frames++; wide_late += !done; }
    done = 0;
}

/* Is the room what the original picture shows? -> cells of 16x16 pixels that agree, in percent */
static int differs_x, differs_y;        /* a pixel of the last cell that does not */

static int compare_room(const uint8_t *bg, int at) {
    const ppu_frame_t *f = ppu_frame();
    int same = 0, all = 0;
    for (int cy = 16; cy < NES_H - 16; cy += 16)
        for (int cx = 16; cx < NES_W - 16; cx += 16) {
            int ok = 1;
            for (int y = cy; y < cy + 16 && ok; y++)
                ok = !memcmp(bg + y * wide_width + at + cx, f->bg + y * NES_W + cx, 16);
            same += ok;
            if (!ok) differs_x = cx, differs_y = cy;
            all++;
        }
    return same * 100 / all;
}

/* ---- other screens ---- */
/* Fixed pictures: tiles beside the visible part of the name table. One that is
 * scrolled sideways goes on in the other table. */
static void extend_tiles(uint8_t *bg, int at) {
    const ppu_frame_t *f = ppu_frame();
    static uint16_t g[2][30][32];
    const uint16_t (*side[2][2])[GROWN];
    int line_of[60];                    /* where each row is on the screen */
    for (int y = 0; y < 60; y++) line_of[y] = 120;
    for (int y = 0; y < NES_H; y++) line_of[(f->line_y[y] + y) % 480 / 8] = y;
    for (int p = 0; p < 2; p++) {
        for (int y = 0; y < 30; y++)
            for (int x = 0; x < 32; x++) {
                static const uint8_t empty[16];
                int t = ppu_tile(x, y + p * 30), l = line_of[y + p * 30], a = (f->line_ctrl[l] & 0x10) << 8 | (t & 255) << 4;
                /* an empty tile looks the same in every palette */
                g[p][y][x] = memcmp(f->line_chr[l][a >> 10] + (a & 0x3FF), empty, 16) ? t : t & 255;
            }
        side[p][0] = side[p][1] = NULL;
    }
    for (int y = 0; y < NES_H; y++) {
        if (!(f->line_mask[y] & 8)) continue;
        int ty = (f->line_y[y] + y) % 480, sx = ((f->line_x[y] + 256) & 511) - 256;
        int table = (f->line_ctrl[y] & 0x10) << 8, still = sx > -8 && sx < 8, p = ty / 240;
        uint8_t *line = bg + y * wide_width;
        if (still && !side[p][0]) for (int r = 0; r < 2; r++) side[p][r] = grown(p, g[p], r);
        for (int x = 0; x < wide_width; x++) {
            if (x == at) x = at + NES_W;
            if (x >= wide_width) break;
            int tx = x - at + sx, col = floor_div(tx, 8);
            uint16_t t = !still ? ppu_tile(col & 63, ty >> 3)
                       : col < 0 ? side[p][0][ty / 8 % 30][-1 - col < GROWN ? -1 - col : GROWN - 1]
                       : col > 31 ? side[p][1][ty / 8 % 30][col - 32 < GROWN ? col - 32 : GROWN - 1] : g[p][ty / 8 % 30][col];
            int a = table | (t & 255) << 4 | (ty & 7), bit = 7 - (tx & 7);
            const uint8_t *c = f->line_chr[y][a >> 10] + (a & 0x3FF);
            int px = (c[0] >> bit & 1) | (c[8] >> bit & 1) << 1;
            line[x] = px ? t >> 8 << 2 | px : 0;
        }
    }
}

void wide_compose(int check) {
    static uint8_t bg[WIDE_MAX * NES_H];
    static uint32_t colors[NES_H][32];
    const ppu_frame_t *f = ppu_frame();
    int margin = (wide_width - NES_W) / 2, at = margin, match = 0, lit = f->line_mask[120] & 8;
    for (int y = 0; y < NES_H; y++) ppu_line_colors(y, colors[y]);
    memset(bg, 0, sizeof bg);
    if (lit && now.playing && !(now.mode & 3)) {
        at = place(now.cam_x, now.cam_y);
        draw_room(bg, now.cam_x, now.cam_y, at);
        match = compare_room(bg, at);
    }
    wide_in_room = match >= (wide_in_room ? 40 : 70);
    if (check) {
        wide_checked++;
        wide_mismatched += wide_in_room && match < 100;
        if (check > 1 || (wide_in_room && match < 100))
            fprintf(stderr, "wide-check frame %ld: area %d camera %d,%d at %d: %d%% %s, mode %d, block %d,%d\n", frame_no, map.area - 1, now.cam_x,
                    now.cam_y, at, match, wide_in_room ? "room" : "other", now.mode, (now.cam_x + differs_x) >> 4 & 127, (now.cam_y + differs_y) >> 4 & 127);
    }
    if (!wide_in_room) {
        at = margin;
        memset(bg, 0, sizeof bg);
        if (lit && !(now.mode & 2)) extend_tiles(bg, at);
    }
    /* Of a room we show our own picture everywhere: at its edges the original is still
     * being drawn, and sometimes it leaves a wrong column behind. */
    if (!wide_in_room || wide_width == NES_W)
        for (int y = 0; y < NES_H; y++) memcpy(bg + y * wide_width + at, f->bg + y * NES_W, NES_W);
    for (int y = 0; y < NES_H; y++)
        for (int x = 0; x < wide_width; x++) wide_fb[y * wide_width + x] = colors[y][bg[y * wide_width + x]];
    if (!wide_no_sprites) draw_sprites(bg, at, colors);
}

/* Nothing is saved: until the game makes its next list, what the sprite
 * memory's page holds is shown as it is. */
size_t wide_state(uint8_t *buf, int save) {
    if (buf && !save) {
        making.count = shown.count = 0;
        object_known = mark_count = in_gauge = ring_replaced = changing = 0;
        wide_in_room = map.area = 0;
        drop_changes();
    }
    return 0;
}

size_t wide_trial_state(uint8_t *buf, int save) { (void)buf; (void)save; return 0; }     /* (the hooks do nothing in a trial run) */
