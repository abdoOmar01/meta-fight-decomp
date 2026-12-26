/* How the enemies of the side view move: gravity, bouncing, turning, and what they leave behind. */
#include "game.h"
#include "funcs.h"

/* ---- new objects ---- */
enum { FIRST_SHOT = 8 * sizeof(Object), LAST_SHOT = 15 * sizeof(Object) };

/* -> its offset, or -1 */
static int free_place(void) {
    for (int at = FIRST_SHOT; at <= (int)LAST_SHOT; at += sizeof(Object))
        if (!objects[at]) return at;
    return -1;
}

/* a copy of this object; X = its offset, A = 0 if there is no room */
ENTRY(f_7_EC69, .keeps = A | X | ZERO, .scratch = {0x100}) {
    int at = free_place();
    if (at >= 0) {
        rX = new_object = at;
        *(Object *)&objects[at] = self;
    } else {
        rX = LAST_SHOT;
    }
    rA = at >= 0;
    NZ(rA);
}
ALSO(f_7_EC81)

/* one of type new_type */
static int shoot(void) {
    int at = free_place();
    if (at < 0) return 0;
    *(Object *)&objects[at] = self;
    objects[at] = new_type;
    return 1;
}

ENTRY(f_7_ECA0, .keeps = A | ZERO) { rA = shoot() ? 0xFF : 0; NZ(rA); }

/* ...now and then */
ENTRY(f_7_EC90, .keeps = A | ZERO) {
    rA = !(frame_count & 0x4C) && !(next_random() & 3) && shoot() ? 0xFF : 0;
    NZ(rA);
}

/* ---- moving, with walls ---- */
/* -> walls_hit */
static void move(void) {
    walls_hit = 0;
    move_x();
    if (stop_x()) walls_hit = WALL_X;
    move_y();
    if (stop_y()) walls_hit |= WALL_Y;
}

static void move_twice(void) {
    walls_hit = 0;
    move_x_twice();
    if (stop_x()) walls_hit = WALL_X;
    move_y_twice();
    if (stop_y()) walls_hit |= WALL_Y;
}

static void bounce(void) {
    if (walls_hit & WALL_X) self.speed_x = -self.speed_x;
    else if (walls_hit & WALL_Y) self.speed_y = -self.speed_y;
}

static void result(void) { rA = walls_hit; NZ(rA); }

ENTRY(f_7_EDDD, .keeps = A | ZERO | NEGATIVE) { move(); result(); }
ENTRY(f_7_EDFF, .keeps = A | ZERO | NEGATIVE) { move_twice(); result(); }
ENTRY(f_7_ECC2, .keeps = A | ZERO | NEGATIVE) { move(); bounce(); result(); }
ENTRY(f_7_ECDE, .keeps = A | ZERO | NEGATIVE) { move_twice(); bounce(); result(); }

/* falling: A = weight; it jumps up from the ground with half of its speed */
#define FASTEST 40
static u8 limited(u8 speed) { return (s8)speed > FASTEST ? FASTEST : (s8)speed < -FASTEST ? -FASTEST : speed; }

static void fall(u8 weight) {
    int speed = (s8)self.speed_y + (s8)weight;
    if (speed == (s8)speed) self.speed_y = speed;
    move_twice();
    bounce();
    if (walls_hit & WALL_Y) self.speed_y = multiply_signed(self.speed_y, 0x40);
    self.speed_y = limited(self.speed_y);
    self.speed_x = limited(self.speed_x);
}

ENTRY(f_7_ECFA, .keeps = A | ZERO | NEGATIVE, .scratch = {0x9B, 0x9C}) { fall(rA); result(); }
ALSO(f_7_EE21)

/* -> it came down on the ground and lies there */
ENTRY(f_7_ED5F, .keeps = A | ZERO, .scratch = {0x9B, 0x9C}) {
    fall(2);
    int lands = walls_hit & WALL_Y && self.speed_y & 0x80;
    if (lands) self.speed_y = 0;
    rA = lands ? 0xFF : 0;
    NZ(rA);
}

/* walks to and fro, and turns around where the ground ends */
ENTRY(f_7_ED89) {
    move();
    bounce();
    if (self.timer) {
        self.timer--;
    } else if (!(blocks[(u8)(self.block + ROW)] & 0x80)) {
        self.speed_x = -self.speed_x;
        self.timer = 32;
    }
}

ENTRY(f_7_ED2B, .keeps = X) {
    self.speed_y += rA;
    self.speed_x += rX;
}

/* ---- directions ---- */
/* it turns by self.more per frame */
ENTRY(f_7_EDD5, .keeps = A | X | Y) { rA = self.direction += self.more; }

/* mirrored at a wall above or below */
ENTRY(f_7_EE32, .keeps = A | X | Y) { rA = self.direction = 0x80 - self.direction; }

/* attributes = A, for a picture that looks to the left */
ENTRY(f_7_EDA8, .keeps = X | Y) { rX = self.speed_x; attributes = self.speed_x & 0x80 ? rA : rA ^ 0x40; }

/* self.more = how many times farther away the player is horizontally than vertically */
static u8 blocks_away(u16 a, u16 b) { u8 d = (u16)(a - b) >> 8; return d & 0x80 ? -d : d; }

ENTRY(f_7_ED37) {
    u8 dx = blocks_away(player.x, self.x), dy = blocks_away(player.y, self.y);
    if (!dy) dy = 1;
    factor_1 = dx / dy;
    factor_2 = dx % dy;
    self.more = factor_1 ? factor_1 : 1;
}

/* ---- numbers ---- */
/* A / 2, X times */
ENTRY(f_7_EDBA, .keeps = A | X | Y) { do rA >>= 1; while (--rX); }
ENTRY(f_7_EDC4, .keeps = A | X | Y) { do rA = (s8)rA >> 1; while (--rX); }

/* distance to the player in 2 pixels */
ENTRY(f_7_C1EF, .keeps = A | X | Y) {
    rA = (u16)(player.x - self.x) >> 5;
    hook_distance_2();
    rX = rA;
}
ENTRY(f_7_C1F2, .keeps = A | X | Y) { rA = rX = (u16)(player.y - self.y) >> 5; }
