/* The tank's gun and special weapons, seen from the side, and explosions. */
#include "game.h"
#include "funcs.h"

#define target ((Object *)&objects[self.state])         /* of a missile */
enum { MISSILE_SHAPES = 0x9961 };

/* a new object goes to where shots begin */
static void go_to_muzzle(void) {
    self.blink = 0;
    self.x += (s8)shot_x;
    self.y += (s8)shot_y;
    self.block = block_index();
    self.direction = shot_way & 3;
}

/* ---- the buttons ---- */
static int add_shot(int first, int last, u8 type) {
    int at = free_slot(first, last);
    if (at >= 0) {
        copy_to(at);
        objects[at] = type;
    }
    return at;
}

static void fire_gun(void) {
    if (add_shot(1, 3, TYPE_GUN) < 0) return;
    gun_level = equipment & HAS_GUN_3 ? 2 : equipment & HAS_GUN_2 ? 1 : 0;
    static const u8 sounds[3] = {0x1F, 0x21, 0x22};
    play_sound(sounds[gun_level]);
}

/* one for each enemy */
static void fire_missiles(void) {
    for (int slot = 6; slot < SLOTS; slot++) {
        if (!ammunition[MISSILES] || object[slot].type < FIRST_ENEMY_TYPE) continue;
        int at = free_slot(2, 5);
        if (at < 0) return;
        ammunition[MISSILES]--;
        copy_to(at);
        object[at / sizeof(Object)].state = slot * sizeof(Object);
        objects[at] = TYPE_MISSILE;
    }
}

static void fire_thunder(void) {
    if (free_slot(5, 5) < 0 || !ammunition[THUNDER]) return;
    ammunition[THUNDER]--;
    add_shot(5, 5, TYPE_THUNDER);
}

static void fire_three(void) {
    for (int slot = 3; slot < 6 && ammunition[THREE_WAY]; slot++)
        if (add_shot(slot, slot, TYPE_THREE_WAY) >= 0) ammunition[THREE_WAY]--;
}

void fire(void) {
    if (!(pressed_once[0] & BUTTON_B)) return;
    if (!(held[0] & BUTTON_DOWN)) fire_gun();
    else if (weapon == MISSILES) fire_missiles();
    else if (weapon == THUNDER) fire_thunder();
    else fire_three();
}
ALSO(f_6_96E2, f_6_96FE)

/* ---- explosions ---- */
static void begin_explosion(u8 type, u8 time_left) {
    self.blink = 0;
    self.timer = time_left;
    self.type = type;
    play_sound(0x28);
}

static void puff(void) { begin_explosion(TYPE_PUFF, 10); }
static void burst(void) { begin_explosion(TYPE_BURST, 12); }

OBJECT(f_6_9B86) { puff(); }
OBJECT(f_6_9B89) { puff(); }
OBJECT(f_6_9BC9) { burst(); }
OBJECT(f_6_9BCC) { burst(); }

static void show_explosion(u16 shapes) {
    if (!visible(16, 16)) {
        remove_object();
        return;
    }
    attributes = 0;
    u8 shape = rd(shapes + (self.timer >> 1));
    if (shape) draw_shape(shape);
}

static void explode(u16 shapes) {
    if (--self.timer & 0x80) remove_object();
    else show_explosion(shapes);
}

enum { PUFF_SHAPES = 0x9BC3, BURST_SHAPES = 0x9C06 };
OBJECT(f_6_9B9B) { show_explosion(PUFF_SHAPES); }
OBJECT(f_6_9B9E) { explode(PUFF_SHAPES); }
OBJECT(f_6_9BDE) { show_explosion(BURST_SHAPES); }
OBJECT(f_6_9BE1) { explode(BURST_SHAPES); }
ALSO(f_6_9BA2, f_6_9BC0, f_6_9BE5, f_6_9C02)

/* ...as a new object */
void small_explosion(void) {
    play_sound(0x28);
    add_object(0x4A);
}

void big_explosion(void) { add_object(0x4C); }

void loud_explosion(void) {
    play_sound(0x28);
    big_explosion();
}

OBJECT(f_6_9B72) { small_explosion(); }
OBJECT(f_6_9B7C) { loud_explosion(); }
OBJECT(f_6_9B81) { big_explosion(); }
ALSO(f_6_9B83)

/* ---- the gun ---- */
enum { GUN_SPEEDS_X = 0x9777, GUN_SPEEDS_Y = 0x977B, GUN_TURNS = 0x9804, GUN_TILES = 0x9808, GUN_SHAPES = 0x980C, GUN_POWERS = 0x982A };
#define SOLID 0x80
#define BREAKABLE 0x40

OBJECT(f_6_9764) {}
OBJECT(f_6_9767) {
    go_to_muzzle();
    self.speed_x = rd(GUN_SPEEDS_X + self.direction);
    self.speed_y = rd(GUN_SPEEDS_Y + self.direction);
    self.type++;
}
ALSO(f_6_9776)

static void show_gun_shot(void) {
    if (!visible(16, 16) || place_shot(rd(GUN_POWERS + gun_level)) & 0x80) {
        remove_shot();
        return;
    }
    source = word(GUN_SHAPES);
    attributes = rd(GUN_TURNS + self.direction);
    if (gun_level) {
        if (gun_level >= 2) attributes |= 3;
        draw_shape_of(self.direction & 1);
    } else {
        tile = rd(GUN_TILES + self.direction);
        draw_sprite();
    }
}

OBJECT(f_6_977F) { show_gun_shot(); }
OBJECT(f_6_9782) {
    set_reach(0x80, 0x80);
    if (gun_level >= 3) {
        move_y_twice();
        move_x_twice();
    } else {
        move_y();
        move_x();
    }
    u8 at = blocks[self.block];
    if (!(at & SOLID)) {
        show_gun_shot();
    } else if (at & BREAKABLE && equipment & HAS_GUN_3) {
        remove_block();
        set_x(0x80);
        set_y(0x80);
        remove_shot();
        burst();
    } else {
        remove_shot();
        puff();
    }
}
ALSO(f_6_97BD)

/* ---- missiles that follow an enemy ---- */
enum { MISSILE_SPEEDS = 0x9898 };       /* y, x; for the next direction 1 further */

static void begin_missile(void) {
    forget_shot();
    go_to_muzzle();
    self.speed_x = rd(MISSILE_SPEEDS + 1 + self.direction);
    self.speed_y = rd(MISSILE_SPEEDS + self.direction);
    self.type++;
    self.timer = self.more = 0xC0;      /* more: it follows */
    play_sound(0x2F);
}

OBJECT(f_6_9877) { begin_missile(); }
OBJECT(f_6_987A) { begin_missile(); }

/* whole blocks, twice, so that the sign tells the shorter way around the map */
static u8 way(u16 to, u16 from) { return ((to >> 8) - (from >> 8)) << 1; }

static void steer_to(u8 *speed, u8 to) {
    if (!to) limit(speed, 16);
    else *speed += to & 0x80 ? -2 : 2;
}

static void show_missile(void) {
    if (!visible(24, 24)) {
        forget_shot();
        return;
    }
    if (place_shot(8) & 0x80) {
        remove_shot();
        return;
    }
    attributes = 0;
    u8 flame = 4;
    source = word(MISSILE_SHAPES);
    if (self.more) {
        self.direction = quarter((target->x >> 8) - (self.x >> 8), (target->y >> 8) - (self.y >> 8));
        flame = time << 1 & 4;
    }
    draw_shape_of(flame + self.direction);
}

OBJECT(f_6_989D) { show_missile(); }
OBJECT(f_6_98A0) {
    set_reach(0x80, 0x80);
    if (!--self.timer) {
        forget_shot();
        puff();
        return;
    }
    if (self.more && !target->type) self.more = 0;
    if (self.more) {
        steer_to(&self.speed_x, way(target->x, self.x));
        steer_to(&self.speed_y, way(target->y, self.y));
    }
    move_y();
    move_x();
    show_missile();
}
ALSO(f_6_990E, f_6_9910)

/* ---- thunder: it grows downwards ---- */
/* one of three pictures, each a list of 8 parts */
enum { THUNDER_PICTURES = 0x99E0, THUNDER_SHAPES = 0x9A73, THUNDER_PLACES = 0x9A8B, THUNDER_TURNS = 0x9AA3 };

static void begin_thunder(void) {
    self.state = self.blink = 0;
    u8 r = time & 3;
    self.direction = rd(THUNDER_PICTURES + (r == 3 ? 0 : r));
    self.type++;
    play_sound(0x4D);
}

OBJECT(f_6_99BF) { begin_thunder(); }
OBJECT(f_6_99C2) { begin_thunder(); }

static void show_thunder(void) {
    if (!visible(16, 16)) {
        remove_shot();
        return;
    }
    u8 x = screen_x;
    self.timer = self.state;
    if (self.state & 8) {
        forget_shot();
    } else {
        screen_x = x + rd(THUNDER_PLACES + self.state + self.direction);
        place_shot(16);
        screen_x = x;
    }
    for (int i = 0; i < 4; i++) {       /* the last 4 parts, upwards */
        if (!(self.timer & 8)) {
            u8 part = self.timer + self.direction;
            screen_x = x + rd(THUNDER_PLACES + part);
            attributes = rd(THUNDER_TURNS + part);
            draw_shape(rd(THUNDER_SHAPES + part));
            screen_x = x;
        }
        screen_y -= 16;
        self.timer--;
    }
    sprites_to_list();
}

OBJECT(f_6_99E3) { show_thunder(); }
OBJECT(f_6_99E6) {
    set_reach(0x80, 0x80);
    if (!(time & 1)) {
        if (++self.state >= 16) {
            remove_shot();
            return;
        }
        self.y += 0x100;
    }
    show_thunder();
}
ALSO(f_6_9A01)

/* ---- three at once: one stays behind, two go to the sides ---- */
enum { SIDE_SPEEDS = 0x9B1D, SPEED_UP = 0x9B6D };       /* for each direction x, y: 1 further */

static void begin_three_way(void) {
    forget_shot();
    play_sound(0x2F);
    self.type++;
    go_to_muzzle();
    self.speed_x = self.speed_y = 0;
    if (object_slot == 3) return;
    self.speed_x = rd(SIDE_SPEEDS + self.direction);
    self.speed_y = rd(SIDE_SPEEDS + 1 + self.direction);
    if (object_slot == 4) return;
    self.speed_x = -self.speed_x;
    self.speed_y = -self.speed_y;
}

OBJECT(f_6_9ADE) { begin_three_way(); }
OBJECT(f_6_9AE1) { begin_three_way(); }

static void show_three_way(void) {
    if (visible(16, 16)) {
        if (!(place_shot(32) & 0x80)) {
            attributes = 0;
            source = word(MISSILE_SHAPES);
            draw_shape_of((time << 1 & 4) + self.direction);
            return;
        }
        loud_explosion();
    }
    remove_shot();
}

OBJECT(f_6_9B22) { show_three_way(); }
OBJECT(f_6_9B25) {
    move_y_twice();
    move_x_twice();
    self.speed_x += rd(SPEED_UP + 1 + self.direction);
    self.speed_y += rd(SPEED_UP + self.direction);
    show_three_way();
}
ALSO(f_6_9B3A)
