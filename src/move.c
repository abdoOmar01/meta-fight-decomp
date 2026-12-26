/* Movement of the current object, and what stops it. */
#include "game.h"
#include "funcs.h"

/* ---- moving ---- */
/* by speed / 256 blocks; the object's place in the ring of blocks goes along */
static void move_from(u8 column) {
    int to = (self.x & 0xFF) + (s8)self.speed_x, step = to >> 8;
    self.x = (u8)((column & 0x7F) + step) << 8 | (to & 0xFF);
    self.block += step;
}

void move_x(void) { move_from(self.x >> 8); }

void move_y(void) {
    int to = (self.y & 0xFF) + (s8)self.speed_y, step = to >> 8;
    self.y = (u8)((self.y >> 8 & 0x7F) + step) << 8 | (to & 0xFF);
    self.block += step * ROW;
}

ENTRY(f_7_D1B8, .keeps = X | Y) { move_x(); }
ENTRY(f_7_D1BA, .keeps = X | Y) { move_from(rA); }
ENTRY(f_7_D1D8, .keeps = X | Y) { move_y(); }
ENTRY(f_7_D1B5, .keeps = X | Y) { move_y(); move_x(); }

/* twice as fast */
void move_x_twice(void) {
    int to = (self.x & 0xFF) + (s8)self.speed_x * 2, step = to >> 8;
    self.block += step;
    self.x = ((self.x + (to & ~0xFF)) & 0x7F00) | (to & 0xFF);
}

void move_y_twice(void) {
    int to = (self.y & 0xFF) + (s8)self.speed_y * 2, step = to >> 8;
    self.block += step * ROW;
    self.y = ((self.y + (to & ~0xFF)) & 0x7F00) | (to & 0xFF);
}

ENTRY(f_7_D201, .keeps = Y) { move_x_twice(); }
ENTRY(f_7_D223, .keeps = Y) { move_y_twice(); }
ENTRY(f_7_D1FE, .keeps = Y) { move_y_twice(); move_x_twice(); }
ALSO(f_7_D203)

/* by a whole block */
ENTRY(f_7_D553) { self.x += 0x100; self.block++; }
ENTRY(f_7_D55D) { self.y += 0x100; self.block += ROW; }
ENTRY(f_7_D567) { self.y -= 0x100; self.block -= ROW; }

/* slower by $10; an upward speed stays as it is */
void slow_down(void) {
    self.speed_x += self.speed_x & 0x80 ? 0x10 : -0x10;
    if (!(self.speed_y & 0x80)) self.speed_y -= 0x10;
}

ENTRY(f_7_D010, .keeps = X | Y) { slow_down(); }

/* ---- walls, for objects smaller than a block ---- */
/* reach_x and reach_y: from its middle to its sides. An object that touches a
 * wall is put next to it. A corner may be $20 inside another block. */
enum { CORNER = 0x20 };
static int solid(u8 at) { return blocks[at] & 0x80; }

static int solid_column(u8 at) {
    int y = self.y & 0xFF;
    return solid(at) || (y + reach_y >= 0x100 + CORNER && solid(at + ROW)) || (y - reach_y < -CORNER && solid(at - ROW));
}

static int solid_row(u8 at) {
    int x = self.x & 0xFF;
    return solid(at) || (x + reach_x >= 0x100 + CORNER && solid(at + 1)) || (x - reach_x < -CORNER && solid(at - 1));
}

int stop_x(void) {
    int x = self.x & 0xFF;
    if (solid_column(x < reach_x ? self.block - 1 : self.block)) x = reach_x;
    else if (solid_column(x + reach_x > 0x100 ? self.block + 1 : self.block)) x = (u8)-reach_x;
    else return 0;
    self.x = (self.x & 0xFF00) | x;
    return 1;
}

int stop_y(void) {
    int y = self.y & 0xFF;
    if (solid_row(y < reach_y ? self.block - ROW : self.block)) y = reach_y;
    else if (solid_row(y + reach_y > 0x100 ? self.block + ROW : self.block)) y = (u8)-reach_y;
    else return 0;
    self.y = (self.y & 0xFF00) | y;
    return 1;
}

/* A = 0: free */
static void stopped(int hit, u8 at) { rA = hit ? at : 0; NZ(rA); }

ENTRY(f_7_D257, .keeps = A | ZERO) { int hit = stop_x(); stopped(hit, self.x); }
ENTRY(f_7_D254, .keeps = A | ZERO) { move_x(); int hit = stop_x(); stopped(hit, self.x); }
ENTRY(f_7_D2BB, .keeps = A | Y | ZERO) { int hit = stop_y(); stopped(hit, self.y); }
ENTRY(f_7_D2B8, .keeps = A | Y | ZERO) { move_y(); int hit = stop_y(); stopped(hit, self.y); }
ALSO(f_7_D25A, f_7_D25C, f_7_D261, f_7_D26D, f_7_D26E, f_7_D27D, f_7_D286)
ALSO(f_7_D2BE, f_7_D2C0, f_7_D2C5, f_7_D2D2, f_7_D2E5, f_7_D2F2, f_7_D31C)

/* a wall throws it back */
ENTRY(f_7_C111, .keeps = A | ZERO) {
    move_x();
    if (stop_x()) stopped(1, self.speed_x = -self.speed_x);
    else stopped(0, 0);
}

/* ---- walls, for objects of any size ---- */
/* Width and height = half of its size in quarters of a block. Looks only where the object goes. */
static int solid_between(u16 from_x, u16 from_y, u16 to_x, u16 to_y) {
    Object old = self;
    self.x = from_x;
    self.y = from_y;
    u8 at = block_index(), x = from_x >> 8, y = from_y >> 8;
    self = old;
    for (;;) {
        if (solid(at)) return 1;
        if (x == to_x >> 8 && y == to_y >> 8) return 0;
        if (x != to_x >> 8) x++, at++;
        else y++, at += ROW;
    }
}

/* the block to which this edge belongs, when the edge is just between two */
static u16 far_edge(u16 at) { return at & 0xFF ? at : at - 0x100; }

#define SIZE_TEMPS 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
int stop_large_x(u8 width, u8 height) {
    u16 w = width << 6, h = height << 6, top = self.y - h, bottom = far_edge(self.y + h);
    int hit = 0;
    if (self.speed_x & 0x80) {
        u16 left = self.x - w;
        if ((hit = solid_between(left, top, left, bottom))) {
            self.x = (self.x & 0xFF00) | (w & 0xFF);
            if (!(w & 0xFF)) { self.x += 0x100; self.block++; }
        }
    } else if (self.speed_x) {
        u16 right = far_edge(self.x + w);
        if ((hit = solid_between(right, top, right, bottom))) self.x = (self.x & 0xFF00) | (-w & 0xFF);
    }
    return hit;
}

int stop_large_y(u8 width, u8 height) {
    u16 w = width << 6, h = height << 6, left = self.x - w, right = far_edge(self.x + w);
    int hit = 0;
    if (self.speed_y & 0x80) {
        u16 top = self.y - h;
        if ((hit = solid_between(left, top, right, top))) {
            self.y = (self.y & 0xFF00) | (h & 0xFF);
            if (!(h & 0xFF)) { self.y += 0x100; self.block += ROW; }
        }
    } else if (self.speed_y) {
        u16 bottom = far_edge(self.y + h);
        if ((hit = solid_between(left, bottom, right, bottom))) self.y = (self.y & 0xFF00) | (-h & 0xFF);
    }
    return hit;
}

ENTRY(f_7_C00C, .keeps = A | ZERO, .scratch = {SIZE_TEMPS}) { stopped(stop_large_x(rX, rY), 0xFF); }
ENTRY(f_7_C012, .keeps = A | ZERO, .scratch = {SIZE_TEMPS}) { stopped(stop_large_y(rX, rY), 0xFF); }
ALSO(f_7_D356, f_7_D366, f_7_D369, f_7_D396, f_7_D3C0, f_7_D3EA, f_7_D414, f_7_D421, f_7_D44E, f_7_D47F, f_7_D484, f_7_D492)
ALSO(f_7_D4A6, f_7_D4B4, f_7_D4C8, f_7_D4D3)
