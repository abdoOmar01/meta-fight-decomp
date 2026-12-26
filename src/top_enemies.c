/* The enemies seen from above, and what they shoot. */
#include "game.h"
#include "funcs.h"

#define HERE blocks[self.block]
#define SOLID 0x80

static int is_negative(u8 n) { return n & 0x80; }
static u8 size_of(u8 n) { return n & 0x80 ? -n : n; }
static u8 halved(u8 n, int times) { return (s8)n >> times; }
static u8 blocks_x(void) { return (u16)(player.x - self.x) >> 8; }
static u8 blocks_y(void) { return (u16)(player.y - self.y) >> 8; }

static void move_both(void) {
    move_y();
    move_x();
}

static void move_both_twice(void) {
    move_y_twice();
    move_x_twice();
}

/* a copy of this one, as another type */
static Object *copy_as(u8 type) {
    int at = copy_object();
    if (at < 0) return 0;
    objects[at] = type;
    return (Object *)&objects[at];
}

/* ---- shots ---- */
enum { ROUND_SHOT = 0x4E };

/* those of flying enemies hurt when they touch the pilot */
static void show_shot(u8 number, u8 colours) {
    if (!visible(16, 16)) {
        remove_object();
        return;
    }
    touches_player(0x20);
    attributes = colours;
    tile = number;
    draw_sprite();
}

static void launch(u8 sound) {
    self.type++;
    self.block = block_index();
    play_sound(sound);
}

/* 4E/4F: one of four in a spiral */
OBJECT(f_3_A5E6) {}
OBJECT(f_3_A5E9) {
    self.more = self.state << 6;
    self.timer = 0x10;
    self.speed_x = self.speed_y = 0;
    launch(0x1B);
}
OBJECT(f_3_A608) { show_shot(ROUND_SHOT, 0); }
OBJECT(f_3_A60B) {
    set_reach(0x80, 0x80);
    if ((frame_count & 3) == self.state) {
        self.timer += 3;
        if (self.timer >= 0x70) {
            remove_object();
            return;
        }
        self.direction = (frame_count << 2) + self.more;
        set_speed(self.timer);
    }
    move_both();
    show_shot(ROUND_SHOT, 0);
}
ALSO(f_3_A607, f_3_A63A, f_3_A63C)

/* 50/51: two in opposite directions; they burst at walls */
OBJECT(f_3_A65A) {}
OBJECT(f_3_A65D) {
    self.type++;
    self.block = block_index();
    self.speed_x = self.state ? 0x20 : 0;
    self.speed_y = self.state ? 0 : 0x20;
    int at = copy_object();
    if (at < 0) return;
    Object *other = (Object *)&objects[at];
    other->speed_x = -self.speed_x;
    other->speed_y = -self.speed_y;
    play_sound(0x1B);
}
OBJECT(f_3_A697) { show_shot(ROUND_SHOT, 0); }
OBJECT(f_3_A69A) {
    set_reach(0x80, 0x80);
    move_both_twice();
    if (HERE & SOLID) {
        blast();
        remove_object();
        return;
    }
    show_shot(ROUND_SHOT, 0);
}
ALSO(f_3_A696, f_3_A6AA)

/* 52-57: straight on, until they touch a wall */
static void fly_to_wall(u8 number, u8 colours) {
    set_reach(0x80, 0x80);
    move_twice();
    if (walls_hit) remove_object();
    else show_shot(number, colours);
}

OBJECT(f_3_A6D0) {}
OBJECT(f_3_A6D3) { self.speed_y = 0x40; launch(0x52); }
OBJECT(f_3_A6E2) { show_shot(0xDB, 3); }
OBJECT(f_3_A6E5) { fly_to_wall(0xDB, 3); }
OBJECT(f_3_A715) {}
OBJECT(f_3_A718) { self.direction = self.timer; set_speed(0x11); launch(0x1B); }
OBJECT(f_3_A72C) { show_shot(ROUND_SHOT, 0); }
OBJECT(f_3_A72F) { fly_to_wall(ROUND_SHOT, 0); }
OBJECT(f_3_A75F) {}
OBJECT(f_3_A762) { set_speed(0x18); self.type++; self.block = block_index(); }
OBJECT(f_3_A76D) { show_shot(ROUND_SHOT, 0); }
OBJECT(f_3_A770) { fly_to_wall(ROUND_SHOT, 0); }
ALSO(f_3_A6E1, f_3_A6F5, f_3_A72B, f_3_A73F, f_3_A76C, f_3_A780)

/* 58/59: aimed at the pilot */
static void aim_slowly(void) {
    aim_at_player();
    self.speed_x = halved(self.speed_x, 1);
    self.speed_y = halved(self.speed_y, 1);
}

static void show_aimed_shot(void) {
    if (!visible(8, 8)) {
        remove_object();
        return;
    }
    touches_player(0x08);
    attributes = 0;
    tile = ROUND_SHOT;
    draw_sprite();
}

OBJECT(f_3_A7A0) {}
OBJECT(f_3_A7A3) { self.type++; aim_slowly(); play_sound(0x1A); }
OBJECT(f_3_A7D3) { show_aimed_shot(); }
OBJECT(f_3_A7D6) {
    set_reach(0x40, 0x40);
    move_both();
    if (HERE & SOLID) {
        small_blast();
        remove_object();
        return;
    }
    show_aimed_shot();
}
ALSO(f_3_A7D2, f_3_A7EC)

/* 48-4D: they can be shot, and end when they touch the pilot or a wall */
static void begin_soft_shot(void) {
    self.health = 0x10;
    self.blink = 0;
    self.type++;
}

static void show_soft_shot(u8 size) {
    if (!visible(size, size) || hit_by_shot(0x10)) {
        remove_object();
        return;
    }
    attributes = 0;
    tile = ROUND_SHOT;
    draw_sprite();
}

static int touches_wall(void) {
    move_x();
    if (stop_x()) return 1;
    move_y();
    return stop_y();
}

enum { TANK_SHOT_SPEEDS = 0xB284 };     /* y for each direction; x begins one further */

OBJECT(f_3_B263) {}
OBJECT(f_3_B266) {
    begin_soft_shot();
    self.timer = 0x40;
    find_on_screen();
    self.speed_x = rd(TANK_SHOT_SPEEDS + 1 + self.direction);
    self.speed_y = rd(TANK_SHOT_SPEEDS + self.direction);
}
OBJECT(f_3_B289) { show_soft_shot(16); }
OBJECT(f_3_B28C) {
    set_reach(0x80, 0x80);
    if (!--self.timer) {
        remove_object();
        return;
    }
    move();
    if (walls_hit) remove_object();
    else show_soft_shot(16);
}

OBJECT(f_3_B306) {}
OBJECT(f_3_B309) {
    begin_soft_shot();
    find_on_screen();
    self.speed_x = sine_32(self.direction + 0x40);
    self.speed_y = sine_32(self.direction);
}
OBJECT(f_3_B325) { show_soft_shot(16); }
OBJECT(f_3_B328) {
    set_reach(0x80, 0x80);
    if (touches_wall()) remove_object();
    else show_soft_shot(16);
}

OBJECT(f_3_B37A) {}
OBJECT(f_3_B37D) {
    begin_soft_shot();
    self.direction = self.timer = 0;
    self.block = block_index();
    aim_slowly();
    play_sound(0x1B);
}
OBJECT(f_3_B3AA) { show_soft_shot(8); }
OBJECT(f_3_B3AD) {
    set_reach(0x40, 0x40);
    if (touches_wall()) remove_object();
    else show_soft_shot(8);
}
ALSO(f_3_B283, f_3_B2A3, f_3_B324, f_3_B340, f_3_B3A9, f_3_B3C5, f_3_B3EB)

/* ---- what the enemies have in common ---- */
/* the table is like that of the side view */
#define VALUES 0xA9C5
enum { ENERGY, DAMAGE, ITEM, CHANCE };

static void choose_values(u8 kind) { above_values = word(VALUES) + kind * 4; }
static u8 value(int which) { return rd(above_values + which); }

static void begin_kind(u8 kind) {
    choose_values(kind);
    self.health = value(ENERGY);
    self.blink = 0;
    self.block = block_index();
    self.type++;
}

static void turn_into_item(void) {
    if (next_random() < value(CHANCE)) copy_as(value(ITEM));
    self.type = 0x14;                   /* it explodes */
}

/* it goes on being drawn in the frame in which it dies */
static void take_hits(u8 kind) {
    choose_values(kind);
    if (!hit_by_shot(value(DAMAGE)) || self.health) return;
    remove_enemy();
    turn_into_item();
}

static void take_one_hit(u8 kind) {
    choose_values(kind);
    if (!hit_by_shot(value(DAMAGE))) return;
    remove_object();
    turn_into_item();
}
ALSO(f_3_A955, f_3_A966, f_3_A982, f_3_A992, f_3_A998, f_3_A99B, f_3_A99E, f_3_A9A0, f_3_A9B5)

/* it does not go into water */
static int touches_water(void) {
    u8 health = self.health;
    int water = in_water(HERE);
    self.health = health;
    return water;
}

static void move_on_land_x(void) {
    move_x();
    if (touches_water()) {
        self.speed_x = -self.x;
        move_x();
    }
}

static void move_on_land_y(void) {
    move_y();
    if (touches_water()) {
        self.speed_y = -self.y;
        move_y();
    }
}
ALSO(f_3_A89A, f_3_A8BF, f_3_A8E4, f_3_A905)

/* under a roof it is only seen now and then */
static int can_be_seen(void) { return !is_cover(HERE) || !(frame_count & 3); }

static void draw_enemy(u8 colours, u8 shape) {
    attributes = colours;
    draw_shape(shape);
}

/* -> it is in the picture; it has been hit, maybe */
static int appears(u8 kind, u8 width, u8 height) {
    if (!visible(width, height)) {
        wait_outside();
        return 0;
    }
    take_hits(kind);
    return 1;
}

/* ---- 2E/2F: two that circle around the pilot ---- */
static void show_satellite(void) {
    u16 x = self.x, y = self.y;
    u8 angle = (frame_count << 2) + self.direction;
    self.x += (s8)multiply_signed(sine(angle), self.timer) * 16;
    self.y += (s8)multiply_signed(cosine(angle), self.timer) * 16;
    self.block = block_index();
    if (!visible(16, 16)) wait_outside();
    take_hits(4);
    face(1);
    tile = 0x3F;
    draw_shape(tile);
    self.x = x;
    self.y = y;
    if (player.type != TYPE_PLAYER) remove_object();
}

OBJECT(f_3_AA07) {}
OBJECT(f_3_AA0A) {
    begin_kind(4);
    self.x = player.x;
    self.y = player.y;
    self.direction = self.more = 0;
    int at = copy_object();
    if (at >= 0) ((Object *)&objects[at])->direction = 0x80;
}
OBJECT(f_3_AA34) { show_satellite(); }
OBJECT(f_3_AA37) {
    set_reach(0x80, 0x80);
    if (player.type != TYPE_PLAYER) {
        remove_enemy();
        return;
    }
    self.more++;                        /* the circle becomes smaller and larger */
    self.timer = halved(is_negative(self.more) ? self.more : -self.more, 1) + 0x54;
    self.speed_x = halved(pixels_x(), 1);
    limit(&self.speed_x, 20);
    self.speed_y = halved(pixels_y(), 1);
    limit(&self.speed_y, 20);
    move_both();
    show_satellite();
}
ALSO(f_3_AA33, f_3_AA83, f_3_AA85)

/* ---- 30/31, 46/47: comes nearer and shoots ---- */
/* The original wanted an eighth of the distance, at most, but takes the wrong number:
 * so it is always as fast as it can be. */
static u8 towards(u8 distance) { return distance & 0x80 ? -8 : 7; }

static void show_follower(u8 kind, u8 colours) {
    if (appears(kind, 16, 16) && can_be_seen()) draw_enemy(colours, frame_count & 8 ? 0x47 : 0x46);
}

static void follow(u8 chance) {
    set_reach(0x80, 0x80);
    self.speed_x = towards(half_pixels_x());
    move_on_land_x();
    stop_x();
    self.speed_y = towards(half_pixels_y());
    move_on_land_y();
    stop_y();
    if (!(next_random() & chance) && !(frame_count & 0xCF)) copy_as(0x58);
}

OBJECT(f_3_AAE7) {}
OBJECT(f_3_AAEA) { begin_kind(5); }
OBJECT(f_3_AAF0) { show_follower(5, 1); }
OBJECT(f_3_AAF3) { follow(0x03); show_follower(5, 1); }
OBJECT(f_3_B590) {}
OBJECT(f_3_B593) { begin_kind(15); }
OBJECT(f_3_B599) { show_follower(15, 0); }
OBJECT(f_3_B59C) { follow(0x40); show_follower(15, 0); }
ALSO(f_3_AAEF, f_3_AB4A, f_3_B598, f_3_B5F3)

/* ---- 32-34: a place from which others fly in from the left or right ---- */
static void show_source(void) { if (!visible(16, 16)) wait_outside(); }

OBJECT(f_3_AB82) {}
OBJECT(f_3_AB85) { begin_kind(6); self.type = 0x33; }
OBJECT(f_3_AB8F) { show_source(); }
OBJECT(f_3_AB92) {
    set_reach(0x80, 0x80);
    if (!(frame_count & 0x1F) && !(next_random() & 0x18)) {
        Object *o = copy_as(0x34);
        if (o) {
            int from_right = next_random() & 0x80;
            o->x = camera_x + (from_right ? 15 : 1) * 0x100;
            rX = (u8 *)o - objects;
            hook_from_edge();
            o->speed_x = from_right ? -48 : 48;
            o->y = (u8)(halved(next_random(), 6) + (self.y >> 8)) << 8 | (self.y & 0xFF);
            play_sound(0x24);
        }
    }
    show_source();
}

static void show_flier(void) {
    if (!visible(16, 16)) {
        remove_object();
        return;
    }
    take_one_hit(6);
    face(0x41);
    draw_shape(rd(0xAC46 + (frame_count >> 3 & 1)));
}

OBJECT(f_3_AC01) { show_flier(); }
OBJECT(f_3_AC04) {
    set_reach(0x80, 0x80);
    self.speed_y = multiply_signed(sine(frame_count << 3), 32);
    move_both();
    show_flier();
}
ALSO(f_3_AB8E, f_3_ABF0, f_3_ABF2, f_3_AC1E, f_3_AC20)

/* ---- 35/36: flies downwards past the pilot and shoots ---- */
static void show_diver(void) {
    if (!visible(16, 16)) {
        remove_object();
        return;
    }
    take_hits(7);
    attributes = 1;
    tile = frame_count & 4 ? 0x37 : 0x38;
    draw_shape(tile);
}

OBJECT(f_3_AC48) {}
OBJECT(f_3_AC4B) {
    if (next_random() & 15) return;
    begin_kind(7);
    self.speed_y = 0x30;
    self.y = camera_y + 0x100;
    self.speed_x = 0;
    self.x = player.x;
    self.x += halved(next_random(), 5) << 8;
    self.block = block_index();
    if (HERE & 0xC0) remove_object();
    hook_from_above();
}
OBJECT(f_3_AC91) { show_diver(); }
OBJECT(f_3_AC94) {
    set_reach(0x80, 0x80);
    if (self.more) self.more--;
    else if (size_of(blocks_y()) < 2 && copy_as(0x58)) self.more = 8;
    move_both();
    show_diver();
}
ALSO(f_3_AC90, f_3_ACC4, f_3_ACC6)

/* ---- 37-3A: guns that stand still ---- */
static void show_spiral_gun(void) {
    if (!visible(16, 16)) {
        remove_object();
        return;
    }
    take_hits(8);
    draw_enemy(1, frame_count & 0x10 ? 0x2F : 0x2E);
}

OBJECT(f_3_ACEE) {}
OBJECT(f_3_ACF1) { begin_kind(8); self.timer = frame_count + 1; }
OBJECT(f_3_ACFC) { show_spiral_gun(); }
OBJECT(f_3_ACFF) {
    set_reach(0x80, 0x80);
    if (!((frame_count ^ self.timer) & 0x7F))
        for (self.state = 3; copy_as(0x4E) && !(--self.state & 0x80);) {}
    show_spiral_gun();
}

static void show_double_gun(void) {
    if (!visible(16, 16)) {
        remove_object();
        return;
    }
    take_hits(9);
    draw_enemy(1, rd(0xADA9 + (frame_count >> 4 & 3)));
}

OBJECT(f_3_AD47) {}
OBJECT(f_3_AD4A) { begin_kind(9); }
OBJECT(f_3_AD50) { show_double_gun(); }
OBJECT(f_3_AD53) {
    set_reach(0x80, 0x80);
    if (!(frame_count & 0x1F)) {
        Object *shot = copy_as(0x50);
        if (shot) {
            shot->state = frame_count & 0x20;   /* by turns sideways and up and down */
            shot->y = self.y - 0x40;
        }
    }
    show_double_gun();
}
ALSO(f_3_ACFB, f_3_AD21, f_3_AD4F, f_3_AD81)

/* ---- 3B-3E: rushes at the pilot, up and down or sideways ---- */
static void show_rusher(void) { draw_enemy(1, rd(0xAE1F + (frame_count >> 4 & 3))); }

static void show_rusher_y(void) { if (appears(10, 16, 16) && can_be_seen()) show_rusher(); }
static void show_rusher_x(void) { if (appears(11, 16, 16)) show_rusher(); }

OBJECT(f_3_ADAD) {}
OBJECT(f_3_ADB0) { begin_kind(10); self.state = 0; }
OBJECT(f_3_ADBA) { show_rusher_y(); }
OBJECT(f_3_ADBD) {
    set_reach(0x80, 0x80);
    if (!self.state && !blocks_x()) {
        self.state++;
        self.speed_x = 0;
        self.speed_y = is_negative(blocks_y()) ? -56 : 56;
    }
    if (self.state) {
        move();
        if (walls_hit) self.state--;
    }
    show_rusher_y();
}

OBJECT(f_3_AE23) {}
OBJECT(f_3_AE26) { begin_kind(11); self.state = 0; }
OBJECT(f_3_AE30) { show_rusher_x(); }
OBJECT(f_3_AE33) {
    set_reach(0x80, 0x80);
    if (!self.state && !blocks_y()) {
        self.state++;
        self.speed_y = 0;
        self.speed_x = is_negative(blocks_x()) ? -56 : 56;
    }
    if (self.state) {
        move();
        if (walls_hit) self.state--;
    }
    show_rusher_x();
}
ALSO(f_3_ADB9, f_3_ADE8, f_3_AE2F, f_3_AE5E)

/* ---- 3F/40: goes to and fro and shoots down when the pilot is below ---- */
static void show_guard(void) { if (appears(12, 16, 16)) draw_enemy(1, frame_count & 0x20 ? 0x4C : 0x4B); }

OBJECT(f_3_AE86) {}
OBJECT(f_3_AE89) { begin_kind(12); self.speed_y = 0; self.speed_x = 9; }
OBJECT(f_3_AE97) { show_guard(); }
OBJECT(f_3_AE9A) {
    set_reach(0x80, 0x80);
    if (self.timer) {
        self.timer--;
    } else if (!(pixels_x() & 0xFC)) {
        self.timer = 0x40;
        Object *shot = copy_as(0x52);
        if (shot) shot->speed_x = halved(player.speed_x, 1);
    }
    move_and_bounce();
    show_guard();
}
ALSO(f_3_AE96, f_3_AED0, f_3_AED2)

/* ---- 24/25: one like the pilot: walks up to them and shoots ---- */
enum { SOLDIER_SPEEDS = 0xAFBA, SOLDIER_WALK = 0xAFBF, SHAPE_SOLDIER = 0x13 };

static void shoot_ahead(void) {
    int at = free_slot(12, 15);
    if (at < 0) return;
    objects[at] = 0x48;
    copy_to(at);
    play_sound(0x1A);
}

static void show_soldier(void) {
    if (!appears(0, 24, 16)) return;
    draw_roof();
    u8 way = self.direction & 3;
    attributes = way == 1 ? 0x40 : 0;
    draw_shape((way == 3 ? 1 : way) * 3 + rd(SOLDIER_WALK + (time >> 3 & 3)) + SHAPE_SOLDIER);
}

static void run_soldier(void) {
    set_reach(0xC0, 0x80);
    if (!(frame_count & 0x1F)) play_sound(0x47);
    if (self.state) {
        self.state--;
    } else {
        self.timer++;
        if (!(self.timer & 0x60)) return;
        if (!(self.timer & 0x1F)) self.direction = quarter_of_player();
    }
    self.speed_x = rd(SOLDIER_SPEEDS + 1 + self.direction);
    self.speed_y = rd(SOLDIER_SPEEDS + self.direction);
    move_on_land_x();
    stop_x();
    move_on_land_y();
    if (stop_y()) {
        self.state = 16;
        self.direction = next_random() & 3;
    }
    if (!(self.timer & 0x1F)) shoot_ahead();
}

OBJECT(f_3_AEF6) {}
OBJECT(f_3_AEF9) { self.timer = self.direction = self.state = 0; begin_kind(0); }
OBJECT(f_3_AF07) { show_soldier(); }
OBJECT(f_3_AF0A) { run_soldier(); show_soldier(); }
ALSO(f_3_AF06, f_3_AF6D, f_3_AF6F, f_3_B24A)

/* ---- 26/27, 2B-2D: hovers over the ground ---- */
static void shoot_at_player(void) {
    int at = free_slot(10, 15);
    if (at < 0) return;
    objects[at] = 0x4C;
    copy_to(at);
}

static void draw_hoverer(void) {
    attributes = 1;
    if ((HERE & 0x24) != 0x04) {
        tile = 0x4C;                    /* shadow */
        draw_sprite();
    }
    screen_y -= 14;
    self.timer++;
    u8 t = self.timer & 0x3F;
    if (t >= 8) attributes = t & 8 ? 0x01 : 0x41;
    draw_shape(t < 8 ? 0x41 : 0x3F);
}

static void show_hoverer(void) { if (appears(1, 16, 16)) draw_hoverer(); }

static void tremble(u8 *speed) {
    *speed += (next_random() & 15) - 8;
    limit(speed, 0x20);
}

static void run_hoverer(void) {
    set_reach(0x80, 0x80);
    if (self.timer & 0x40) return;
    if (!(self.timer & 0x3F)) {
        shoot_at_player();
        u8 way = quarter_of_player();
        self.speed_x = rd(0xB052 + way);
        self.speed_y = rd(0xB051 + way);
    }
    tremble(&self.speed_x);
    tremble(&self.speed_y);
    move_x();
    if (stop_x()) self.speed_x = -self.speed_x;
    move_y();
    if (stop_y()) self.speed_y = -self.speed_y;
}

OBJECT(f_3_AFC3) {}
OBJECT(f_3_AFC6) { self.direction = self.timer = 0; begin_kind(1); }
OBJECT(f_3_AFD2) { show_hoverer(); }
OBJECT(f_3_AFD5) { run_hoverer(); show_hoverer(); }

/* 2B: a place that makes 2C, which comes in from any side */
static void show_hoverer_source(void) { if (!visible(16, 16)) remove_object(); }

OBJECT(f_3_B191) { show_hoverer_source(); }
OBJECT(f_3_B194) {
    int at = free_slot(7, 15);
    if (at >= 0) objects[at] = 0x2C;
    show_hoverer_source();
}

OBJECT(f_3_B1B5) {}
OBJECT(f_3_B1B8) {
    u8 r = next_random(), outside = r & 1 ? 0xFF : 0x20, along = r >> 1 & 15;
    u8 column = r & 0x80 ? along : outside, row = r & 0x80 ? outside : along;
    self.x = camera_x + column * 0x100;
    self.y = camera_y + row * 0x100;
    hook_from_left();
    self.direction = rd(0xB212 + quarter_of_player());
    self.direction += (next_random() & 0x3F) - 0x20;
    self.speed_x = sine_32(self.direction + 0x40);
    self.speed_y = sine_32(self.direction);
    self.type++;
    self.state = 0x70;
}

static void show_passing_hoverer(void) {
    if (!visible(16, 16)) return;
    take_hits(3);
    draw_hoverer();
}

OBJECT(f_3_B216) { show_passing_hoverer(); }
OBJECT(f_3_B219) {
    set_reach(0x80, 0x80);
    if (!--self.state) {
        remove_object();
        return;
    }
    if (!(self.state & 15)) shoot_at_player();
    move_both();
    show_passing_hoverer();
}
ALSO(f_3_AFD1, f_3_B039, f_3_B056, f_3_B1A4, f_3_B211, f_3_B234, f_3_B236, f_3_B366)

/* ---- 28-2A: comes out of the ground, jumps from block to block and shoots ---- */
enum { JUMPS_Y = 0xB17A, JUMP_BLOCKS = 0xB17F, JUMP_PIXELS_Y = 0xB183 };        /* x: one further than y */

static void draw_jumper(void) { draw_enemy(2, 0x3D); }

static void show_hidden_jumper(void) {
    if (!visible(24, 16)) {
        wait_outside();
        return;
    }
    u8 t = self.timer;
    int flickers = t < 8 || (t >= 0x30 && t < 0x38);
    if (t >= 0x38 || (flickers && t & 1)) draw_jumper();
    else draw_enemy(1, 0x3B);
}

OBJECT(f_3_B08F) {}
OBJECT(f_3_B092) { self.state = self.direction = 0; self.timer = 0x30; begin_kind(2); }
OBJECT(f_3_B0A2) { show_hidden_jumper(); }
OBJECT(f_3_B0A5) {
    if (--self.timer & 0x80) {
        self.timer = 0x80;
        self.type++;
        self.state = 0;
        play_sound(0x48);
    }
    show_hidden_jumper();
}

static void show_jumper(void) {
    if (!appears(2, 24, 16)) return;
    if (self.state && !(self.state & 1)) {
        screen_x += rd(JUMP_PIXELS_Y + 1 + self.direction);
        screen_y += rd(JUMP_PIXELS_Y + self.direction);
    }
    draw_roof();
    draw_jumper();
}

OBJECT(f_3_B0E8) { show_jumper(); }
OBJECT(f_3_B0EB) {
    set_reach(0xC0, 0x80);
    if (--self.state & 0x80) self.state++;
    if (!++self.timer) {
        self.timer = 0x40;
        self.type--;
    }
    if (!(self.timer & 15)) {
        if (!(self.timer & 0x30)) {
            shoot_at_player();
            self.direction = quarter_of_player();
        } else {
            self.direction = next_random() & 3;
        }
        u8 to = self.block + rd(JUMP_BLOCKS + self.direction);
        if (!(blocks[to] & 0xC0)) {
            self.block = to;
            self.x += rd(JUMPS_Y + 1 + self.direction) << 8;
            self.y += rd(JUMPS_Y + self.direction) << 8;
            self.state = 8;
        }
    }
    show_jumper();
}
ALSO(f_3_B0A1, f_3_B0B8, f_3_B0BA, f_3_B146, f_3_B188)

/* ---- 41-43: shoots eight times when it is touched or hit ---- */
static void begin_answer(void) {
    self.state = rd(0xB484 + quarter_of_player());
    self.timer = 8;
    self.more = 32;
    self.type = 0x43;
}

static void show_touchy(void) {
    if (!visible(16, 16)) {
        wait_outside();
        return;
    }
    choose_values(13);
    if (hit_by_shot(value(DAMAGE))) begin_answer();
    if (!(frame_count & 0x1F)) {
        if (!(next_random() & 3)) self.more = 16;
    }
    draw_enemy(1, self.more & 5 ? 0x39 : 0x3A);
}

OBJECT(f_3_B3FD) {}
OBJECT(f_3_B400) { self.more = 0; begin_kind(13); }
OBJECT(f_3_B40A) { show_touchy(); }
OBJECT(f_3_B40D) {
    set_reach(0x80, 0x80);
    if (self.more) self.more--;
    if (size_of(blocks_x()) < 2 && size_of(blocks_y()) < 2) begin_answer();
    show_touchy();
}

static void show_answering(void) {
    if (!visible(16, 16)) {
        wait_outside();
        return;
    }
    choose_values(13);
    hit_by_shot(value(DAMAGE));
    if (!self.timer && !self.health) {
        remove_enemy();
        turn_into_item();
    }
    draw_enemy(1, 0x39);
}

OBJECT(f_3_B488) { show_answering(); }
OBJECT(f_3_B48B) {
    set_reach(0x80, 0x80);
    Object *shot = copy_as(0x54);
    if (shot) shot->timer = self.state;         /* its direction */
    self.state += 8;
    if (!--self.timer) self.type--;
    show_answering();
}
ALSO(f_3_B409, f_3_B43E, f_3_B440, f_3_B4AF, f_3_B4DF)

/* ---- 44/45: a large one that floats after the pilot ---- */
static void show_floater(void) {
    if (!appears(14, 24, 24)) return;
    screen_y += 8;
    if ((blocks[(u8)(self.block + ROW)] & 0x24) != 0x04) {
        attributes = 1;
        tile = 0x4C;                    /* shadow */
        draw_sprite();
    }
    screen_y -= 18;
    screen_y += multiply_signed(cosine(frame_count << 1), 6);
    draw_roof();
    draw_enemy(1, frame_count & 8 ? 0x26 : 0x25);
}

OBJECT(f_3_B4F5) {}
OBJECT(f_3_B4F8) { self.speed_x = 0; begin_kind(14); }
OBJECT(f_3_B502) { show_floater(); }
OBJECT(f_3_B505) {
    set_reach(0xC0, 0xC0);
    self.speed_x = towards(pixels_x());
    self.speed_y = towards(pixels_y());
    move();
    show_floater();
}
ALSO(f_3_B501, f_3_B536, f_3_B538)
