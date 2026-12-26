/* Numbers: distances, products, sines, random numbers. */
#include "game.h"
#include "funcs.h"

/* ---- how far away is the player? ---- */
static void distance(u16 player_at, u16 own) {
    u16 d = player_at - own;
    rX = d & 0xFF;
    rA = d >> 8;
    NZ(rA);
    fC = player_at >= own;
}

/* 1/256 blocks: A, X = high and low byte */
ENTRY(f_7_EE47, .keeps = A | X | Y | CARRY | ZERO | NEGATIVE) { distance(player.x, self.x); }
ENTRY(f_7_EE54, .keeps = A | X | Y | CARRY | ZERO | NEGATIVE) { distance(player.y, self.y); }

/* pixels; the wide picture limits what does not fit into 8 bits */
u8 pixels_x(void) {
    rA = (u16)(player.x - self.x) >> 4;
    hook_distance();
    return rA;
}

u8 pixels_y(void) { return (u16)(player.y - self.y) >> 4; }

ENTRY(f_7_EE61, .keeps = A | X | Y) { rA = rX = pixels_x(); }
ENTRY(f_7_EE7A, .keeps = A | X | Y) { rA = rX = pixels_y(); }

/* ---- products ---- */
/* The bits that fall off on the way are lost, so the result can be a little too small. */
u8 multiply(u8 a, u8 b) {
    u8 sum = 0;
    for (int i = 0; i < 8; i++, a <<= 1, b >>= 1)
        if (a & 0x80) sum += b;
    return sum >> 1;
}

/* a = -127..127, b = 0..255 */
u8 multiply_signed(u8 a, u8 b) {
    u8 twice = a << 1;
    return a & 0x80 ? -multiply(b, -twice) : multiply(b, twice);
}

static void product(u8 a, u8 b) {
    rA = multiply_signed(a, b);
    factor_1 = a & 0x80 ? -rA : rA;
    factor_2 = 0;
    rX = 0;
}

ENTRY(f_7_EEF0, .keeps = A | X | Y) { product(rA, rY); }
ALSO(f_7_EEDC)

/* factor_1 / factor_2 -> A; the rest goes to factor_2 */
ENTRY(f_7_EEC5, .keeps = A | Y | ZERO) {
    u8 rest = 0, divisor = factor_2;
    for (int i = 0; i < 8; i++) {
        rest = rest << 1 | factor_1 >> 7;
        factor_1 <<= 1;
        if (rest >= divisor) rest -= divisor, factor_1 |= 1;
    }
    factor_2 = rest;
    rA = factor_1;
    NZ(rA);
}

/* ---- sines ---- */
#define SINES 0xEF5C            /* a quarter of a circle, 0..127 */

u8 sine(u8 angle) {
    u8 a = angle & 0x7F;
    u8 v = rd(SINES + (a > 0x40 ? 0x80 - a : a));
    return angle & 0x80 ? -v : v;
}

u8 cosine(u8 angle) { return sine(angle + 0x40); }

ENTRY(f_7_EF2C, .keeps = A | Y) { rA = cosine(rA); }
ENTRY(f_7_EF2F, .keeps = A | Y) { rA = sine(rA); }
ENTRY(f_7_EF0B, .keeps = A | X | Y) { product(cosine(rA), rY); }
ENTRY(f_7_EF11, .keeps = A | X | Y) { product(sine(rA), rY); }

/* so fast in its direction */
void set_speed(u8 speed) {
    self.speed_x = multiply_signed(cosine(self.direction), speed);
    self.speed_y = multiply_signed(sine(self.direction), speed);
}

ENTRY(f_7_EF17, .keeps = X | Y, .scratch = {0x9B, 0x9C}) { set_speed(rY); rX = 0; }

/* ---- small things ---- */
u8 next_random(void) { return random = random * 5 - 1; }

ENTRY(f_7_F499, .keeps = A | X | Y | CARRY | ZERO | NEGATIVE) {
    fC = (u8)(random * 5) != 0;
    rA = next_random();
    NZ(rA);
}

/* two decimal digits, at most 99 */
u8 to_bcd(u8 n) { return n >= 99 ? 0x99 : n / 10 << 4 | n % 10; }

ENTRY(f_7_F40B, .keeps = A | Y) {
    if (rA < 99) {
        ram[1] = rA / 10;
        ram[0] = rA % 10;
    } else {
        ram[0] = rA;
    }
    rA = to_bcd(rA);
}

/* the flag says whether A is negative */
ENTRY(f_7_F434, .keeps = A | X | Y) { if (fN) rA = -rA; }

/* the speed may not go beyond -most..most */
void limit(u8 *speed, u8 most) {
    if (*speed & 0x80) {
        most = -most;
        if (most >= *speed) *speed = most;
    } else if (most < *speed) {
        *speed = most;
    }
}

ENTRY(f_7_F43C, .keeps = A | X | Y) {
    rY = ram[rX];
    limit(&ram[rX], rA);
    if (rY & 0x80) rA = -rA;
}

ENTRY(f_7_F468, .keeps = A | X | Y | CARRY | ZERO | NEGATIVE) {
    fC = rA & 1;
    rA = (s8)rA >> 1;
    NZ(rA);
}
