/* The enemies of the side view.
 *
 * Each has two types: the first sets it up and goes on to the second. */
#include "game.h"
#include "funcs.h"

/* ---- what most of them do ---- */
#define GROUND_BELOW (blocks[(u8)(self.block + ROW)] & 0x80)
#define HIT_X (walls_hit & WALL_X)
#define HIT_Y (walls_hit & WALL_Y)

static u8 blocks_x(void) { return (u16)(player.x - self.x) >> 8; }     /* to the player, with a sign */
static u8 blocks_y(void) { return (u16)(player.y - self.y) >> 8; }
static u8 size_of(u8 n) { return n & 0x80 ? -n : n; }
static int is_negative(u8 n) { return n & 0x80; }
static int goes_to_player(void) { return !is_negative(blocks_x() ^ self.speed_x); }
static void turn_back(void) { self.speed_x = -self.speed_x; }
static u8 halved(u8 n, int times) { return (s8)n >> times; }

static void accelerate(u8 x, u8 y) {
    self.speed_x += x;
    self.speed_y += y;
}

/* -> it is in the picture and still alive */
static int appears(u8 kind, u8 width, u8 height) {
    if (!visible(width, height)) wait_outside();
    else if (enemy_dies(kind)) destroy_enemy();
    else return 1;
    return 0;
}

/* those that come out of nowhere are not in the area's list */
static int child_appears(u8 kind) {
    if (!visible(16, 16)) remove_object();
    else if (enemy_dies(kind)) destroy_child();
    else return 1;
    return 0;
}

/* with a sprite palette, looking to where it goes */
static void draw_looking(u8 colours, u8 shape) {
    face(colours);
    draw_shape(shape);
}

static void shoot_type(u8 type) {
    new_type = type;
    shoot();
}

static int shoot_type_sometimes(u8 type) {
    new_type = type;
    return shoot_sometimes();
}

/* starts to the player, or away from an odd column */
static void go_to_player(u8 speed) { self.speed_x = is_negative(blocks_x()) ? -speed : speed; }
static void go_by_column(u8 speed) { self.speed_x = self.x & 0x100 ? -speed : speed; }

/* ---- 54/55, 62/63: walks up to the player and hops ---- */
static void begin_hopper(u8 kind, u8 speed) {
    begin_enemy(kind);
    self.state = 1;                     /* in the air */
    self.speed_y = 0;
    go_to_player(speed);
    self.timer = self.direction = self.more = 0;
}

static void hop(u8 speed, u8 jump) {
    set_reach(0x80, 0x40);
    if (self.state) {
        accelerate(0, 2);
        limit(&self.speed_y, 0x30);
        move();
        if (HIT_Y && !is_negative(self.speed_y)) {
            self.state--;
            self.speed_y = 0;
        }
        return;
    }
    if (self.more) {
        self.more--;
    } else {
        if (!(frame_count & 15)) play_sound(0x42);
        if (!goes_to_player()) {
            go_to_player(speed);
            self.more = (next_random() & 15) + 24;
        }
    }
    if (!GROUND_BELOW) {
        self.state++;
        return;
    }
    move();
    if (!HIT_X) return;
    if (next_random() & 15) {
        play_sound(0x29);
        self.speed_y = -jump;
        self.state++;
    } else {
        self.more = (next_random() & 15) + 48;
        turn_back();
    }
}

static void show_hopper(u8 kind, u8 colours) {
    if (!appears(kind, 16, 8)) return;
    face(colours);
    if (--self.timer & 0x80) {
        self.timer = 12;
        if (--self.direction & 0x80) self.direction = 2;        /* the picture */
    }
    draw_shape(rd(0xA4CC + self.direction));
}

OBJECT(f_6_A3D3) {}
OBJECT(f_6_A3D6) { begin_hopper(0, 15); }
OBJECT(f_6_A3FC) { show_hopper(0, 1); }
OBJECT(f_6_A3FF) { hop(15, 32); show_hopper(0, 1); }

OBJECT(f_6_A8C3) {}
OBJECT(f_6_A8C6) { begin_hopper(6, 17); }
OBJECT(f_6_A8EC) { show_hopper(6, 0); }
OBJECT(f_6_A8EF) { hop(17, 46); show_hopper(6, 0); }

/* ---- 56-5A, 8C-8F: crawls along walls, and flies to the player when it is in line ---- */
/* self.state: b7 = the wall is on its other side; it tells how it is turned, too */
typedef struct {
    u8 crawls, flies;                   /* speeds */
    u8 kind, flying_kind;
    u16 looks, flying_looks;            /* attributes and shape for each direction */
    u8 colours;
} Crawler;
static const Crawler crawler = {0x10, 0x40, 1, 2, 0xA6B0, 0xA6C0, 1};
static const Crawler fast_crawler = {0x18, 0x60, 0x1C, 0x1C, 0xBA61, 0xBA71, 0};

static void begin_crawler(u8 speed, u8 kind, int upside_down) {
    int odd = self.x & 0x100;
    self.state = odd ? 0xA0 : 0x60;
    self.direction = upside_down ? (odd ? 0x20 : 0x60) : odd ? 0xA0 : 0xE0;
    set_speed(speed);
    self.timer = self.more = 0;
    begin_enemy(kind);
}

static void crawl(u8 speed) {
    move();
    u8 wall = walls_hit;
    if (!self.timer) {
        if (!wall || wall == (WALL_X | WALL_Y)) self.timer = 8;         /* a corner */
        return;
    }
    if (self.timer-- & 3 || !self.timer) return;
    if (self.state & 0x80) wall ^= WALL_X | WALL_Y;
    if (!wall) self.direction -= 0x40;
    else if (wall == (WALL_X | WALL_Y)) self.direction += 0x40;
    else return;
    set_speed(speed);
}

static u8 way_to_player(void) {
    u8 x = blocks_x(), y = blocks_y();
    if (size_of(y) < size_of(x)) return is_negative(x) ? 0x80 : 0;
    return is_negative(y) ? 0xC0 : 0x40;
}

static int in_line(void) {
    return !(pixels_x() & 0xFC) ? blocks_y() != 0 : !(pixels_y() & 0xFC) && blocks_x();
}

static void show_crawler(const Crawler *c) {
    if (!appears(c->kind, 16, 16)) return;
    u8 look = ((u8)(self.direction - 0x20) >> 1 | (self.state & 0x80)) >> 4;
    attributes = rd(c->looks + look) | c->colours;
    draw_shape((frame_count >> 3 & 1) | rd(c->looks + 1 + look));
}

static void run_crawler(const Crawler *c) {
    set_reach(0x80, 0x80);
    crawl(c->crawls);
    if (in_line()) {
        u8 way = way_to_player();
        if (way == (u8)(self.state + self.direction)) {         /* away from its wall */
            self.direction = way;
            set_speed(c->flies);
            self.timer = 16;
            self.type++;
            return;
        }
    }
    show_crawler(c);
}

static void show_flying_crawler(const Crawler *c) {
    if (!appears(c->flying_kind, 16, 16)) return;
    u8 look = self.direction >> 5;
    attributes = rd(c->flying_looks + look) | c->colours;
    draw_shape(rd(c->flying_looks + 1 + look));
}

static void run_flying_crawler(const Crawler *c) {
    set_reach(0x80, 0x80);
    if (self.timer) {
        play_sound(0x43);
        self.timer--;
    } else {
        move();
        if (walls_hit) {                /* it crawls on from there */
            self.state = next_random() & 0x40 ? 0x60 : 0xA0;
            self.direction += self.state;
            set_speed(c->crawls);
            self.timer = 0;
            self.type--;
            return;
        }
    }
    show_flying_crawler(c);
}

OBJECT(f_6_A4CF) {}
OBJECT(f_6_A4D2) { begin_crawler(0x10, 2, 0); self.type = 0x59; }
OBJECT(f_6_A4FF) {}
OBJECT(f_6_A502) { begin_crawler(0x10, 2, 1); }
OBJECT(f_6_A52B) { show_crawler(&crawler); }
OBJECT(f_6_A52E) { run_crawler(&crawler); }
OBJECT(f_6_A5B3) { show_flying_crawler(&crawler); }
OBJECT(f_6_A5B6) { run_flying_crawler(&crawler); }

OBJECT(f_6_B90B) {}
OBJECT(f_6_B90E) { begin_crawler(0x18, 0x1C, 0); self.type = 0x8E; }
OBJECT(f_6_B93B) {}
OBJECT(f_6_B93E) { begin_crawler(0x18, 0x1D, 1); self.type = 0x8E; }
OBJECT(f_6_B96B) { show_crawler(&fast_crawler); }
OBJECT(f_6_B96E) { run_crawler(&fast_crawler); }
OBJECT(f_6_B9F1) { show_flying_crawler(&fast_crawler); }
OBJECT(f_6_B9F4) { run_flying_crawler(&fast_crawler); }

/* ---- 5B/5C: sits on a ceiling and drops an egg once ---- */
static void show_nest(void) {
    if (!appears(3, 16, 16)) return;
    attributes = 0;
    draw_shape(self.state ? 0x10 : 0x0E);
}

OBJECT(f_6_A6C8) {}
OBJECT(f_6_A6CB) { begin_enemy(3); self.state = 0; }
OBJECT(f_6_A6D5) { show_nest(); }
OBJECT(f_6_A6D8) {
    set_reach(0x80, 0x80);
    u8 down = blocks_y();
    if (!self.state && !is_negative(down) && size_of(blocks_x()) < (down >> 1) + 1) {
        /* without room for one more, the last object becomes the egg */
        int at = copy_object();
        objects[at < 0 ? LAST_ENEMY : at] = 0x42;
        self.state++;
    }
    show_nest();
}

/* ---- 5D/5E, 7A/7B: falls down, then walks; jumps where the ground ends ---- */
static void begin_walker(u8 kind) {
    begin_enemy(kind);
    go_by_column(12);
    self.speed_y = self.state = self.timer = 0;
}

static void walk_or_jump(void) {
    if (GROUND_BELOW) return;
    if (next_random() & 15) {
        turn_back();
    } else {
        self.speed_y = -32;
        self.state = 0;
    }
}

/* -> it is on the ground */
static int land_walker(void) {
    set_reach(0x80, 0xC0);
    if (!self.state) {
        if (!lands()) return 0;
        self.state++;
    }
    move_and_bounce();
    return 1;
}

static void show_shooting_walker(void) {
    if (appears(4, 16, 24)) draw_looking(1, frame_count & 0x10 ? 0x7F : 0x7E);
}

OBJECT(f_6_A73C) {}
OBJECT(f_6_A73F) { begin_walker(4); }
OBJECT(f_6_A75B) { show_shooting_walker(); }
OBJECT(f_6_A75E) {
    if (land_walker()) {
        if (goes_to_player()) {
            new_direction = self.speed_x & 0x80;
            new_speed = 0x20;
            shoot_type_sometimes(0x48);
        }
        walk_or_jump();
    }
    show_shooting_walker();
}

static void show_walker(void) {
    if (appears(0x12, 16, 16)) draw_looking(1, rd(0xB1CB + (frame_count >> 4 & 3)));
}

OBJECT(f_6_B15F) {}
OBJECT(f_6_B162) { begin_walker(0x12); }
OBJECT(f_6_B180) { show_walker(); }
OBJECT(f_6_B183) {
    if (land_walker()) walk_or_jump();
    show_walker();
}

/* ---- 5F-61: jumps towards the player, or walks for a while ---- */
static void show_jumper(void) { if (appears(5, 16, 24)) draw_looking(1, self.timer ? 2 : 3); }

OBJECT(f_6_A7BC) {}
OBJECT(f_6_A7BF) {
    begin_enemy(5);
    self.more = 0x30;
    self.direction = is_negative(blocks_x()) ? 0xC8 : 0xB8;
    self.speed_x = self.speed_y = self.timer = 0;
}

static void jump(void) {
    set_reach(0x80, 0xC0);
    if (self.timer) {
        self.timer--;
        return;
    }
    fall(4);
    if (!HIT_Y || !is_negative(self.speed_y)) return;
    self.timer = 10;
    if (next_random() != 0xFF && frame_count & 0x80) {
        self.type++;
        return;
    }
    play_sound(0x29);
    self.direction = is_negative(blocks_x()) ? 0xB8 : 0xC8;
    set_speed((next_random() & 15) + self.more);
}

OBJECT(f_6_A7DF) { show_jumper(); }
OBJECT(f_6_A7E2) { jump(); show_jumper(); }

static void show_walking_jumper(void) {
    if (appears(5, 16, 24)) draw_looking(1, rd(0xA8BF + (frame_count >> 4 & 3)));
}

OBJECT(f_6_A85F) { show_walking_jumper(); }
OBJECT(f_6_A862) {
    set_reach(0x80, 0xC0);
    self.speed_y = 0;
    self.speed_x = is_negative(self.speed_x) ? -8 : 8;
    patrol();
    if (!(next_random() & 0x3F) && !(frame_count & 0x80)) {
        play_sound(0x29);
        self.type--;
    }
    show_walking_jumper();
}

/* ---- 64/65: a bomb: when hit, it bursts into six parts ---- */
static void show_bomb(void) {
    if (!visible(16, 16)) {
        wait_outside();
        return;
    }
    screen_y += 4;
    enemy_dies(7);
    if (!tile) {                        /* any hit is enough */
        destroy_enemy();
        for (int i = 0; i < 6; i++) shoot_type(0x44);
    }
    attributes = 0x41;
    if (frame_count & 0x20) {
        if (!(frame_count & 0x1F)) play_sound(0x20);
        draw_shape(0x88);
    } else {
        draw_shape(0x89);
    }
}

OBJECT(f_6_A9BC) {}
OBJECT(f_6_A9BF) { begin_enemy(7); self.speed_x = self.speed_y = 0; self.state = 1; }
OBJECT(f_6_A9CF) { show_bomb(); }
OBJECT(f_6_A9D2) {
    set_reach(0x80, 0x80);
    if (self.state && lands()) {
        self.speed_x = 0;
    } else {
        if (self.state) self.state++;
        if (!GROUND_BELOW) self.state--;
    }
    show_bomb();
}

/* ---- 66/67: turns faster and faster, and then throws ---- */
static void show_spinner(void) {
    if (!appears(8, 16, 16)) return;
    u8 look = turn_further() >> 4 & 0x0E;
    attributes = rd(0xAAF5 + look);
    draw_shape(rd(0xAAF4 + look));
}

static void spin(void) {
    set_reach(0x80, 0x80);
    self.timer++;
    if (self.timer & 1) return;
    if (self.timer & 0x80) {
        if (self.more < 2) return;
        self.more--;
    } else {
        if (self.more >= 32) return;
        self.more++;
    }
    if (self.more < 4 || self.timer & 7) return;
    int at = copy_object();
    if (at < 0) return;
    Object *shot = (Object *)&objects[at];
    shot->direction = next_random() & 0x40 ? 0 : 0x80;
    shot->timer = self.more * 2 + 1;    /* its speed */
    shot->y = self.y + 0x40;
    shot->type = 0x46;
}

OBJECT(f_6_AA4B) {}
OBJECT(f_6_AA4E) { begin_enemy(8); self.more = 2; self.timer = next_random(); }
OBJECT(f_6_AA5D) { show_spinner(); }
OBJECT(f_6_AA60) { spin(); show_spinner(); }

/* ---- 68/69: waits on a ceiling, drops when the player comes, and shoots ---- */
enum { DROPPED = 0x80, SHUT = 0x40, ON_GROUND = 0x01 };         /* self.state */

static void show_lurker(void) {
    if (!appears(9, 16, 16)) return;
    attributes = 0x41;
    draw_shape(self.state & SHUT ? 0x75 : 0x74);
}

static int player_within(u8 x, u8 y) { return size_of(blocks_y()) < y && size_of(blocks_x()) < x; }

OBJECT(f_6_AB04) {}
OBJECT(f_6_AB07) { begin_enemy(9); self.speed_x = self.speed_y = self.state = 0; }
OBJECT(f_6_AB15) { show_lurker(); }
OBJECT(f_6_AB18) {
    set_reach(0x80, 0x80);
    if (!(self.state & DROPPED)) {
        if (player_within(3, 4)) self.state = DROPPED;
        self.state |= SHUT;
    } else if (!(self.state & ON_GROUND)) {
        fall(2);
        if (HIT_Y) {
            self.speed_y = 0;
            self.state++;
            self.state |= SHUT;
        }
    } else if (player_within(8, 4)) {
        if (!(frame_count & 0x1F)) shoot_type(0x38);
        self.state &= ~SHUT;
    } else {
        self.state |= SHUT;
    }
    show_lurker();
}

/* ---- 6A/6B: flies to and fro and drops bombs ---- */
static void show_bomber(void) { if (appears(10, 16, 16)) draw_looking(1, frame_count & 0x10 ? 0x79 : 0x78); }

OBJECT(f_6_ABC0) {}
OBJECT(f_6_ABC3) { begin_enemy(10); self.speed_y = 0; go_to_player(16); }
OBJECT(f_6_ABDD) { show_bomber(); }
OBJECT(f_6_ABE0) {
    set_reach(0x80, 0x80);
    move_and_bounce();
    if (!(frame_count & 0x4F)) {
        u8 down = blocks_y();
        if (!is_negative(down) && down >= 3) shoot_type(0x3C);
    }
    show_bomber();
}

/* ---- 6C/6D, 74/75: flies over the player, drops something and makes a loop ---- */
static void begin_looper(u8 kind) {
    begin_enemy(kind);
    self.direction = blocks_x() & 0x80;
    self.more = self.direction ? 16 : -16;
    self.state = self.timer = 0;
    set_speed(40);
}

/* the loop goes upwards */
static void choose_loop(void) { if (!is_negative(self.speed_x)) self.more = -size_of(self.more); }

static void drop_grenade(void) {
    shoot_type(0x38);
    choose_loop();
}

static void drop_egg(void) {
    int at = copy_object();
    if (at < 0) return;
    objects[at] = 0x3A;
    choose_loop();
}

static void loop(void (*drop)(void)) {
    set_reach(0x80, 0x80);
    if (self.timer) self.timer--;
    if (self.state) {
        if (!(turn_further() & 0x3F)) self.state = 0;
        set_speed(40);
        move();
        return;
    }
    if (!blocks_x() && !self.timer) {
        drop();
        self.timer = 64;
        self.state = 1;
    }
    move();
    if (HIT_X) {
        turn_at_floor();
        set_speed(40);
    }
}

static void show_grenade_looper(void) {
    if (!visible(16, 16)) remove_enemy();
    else if (enemy_dies(11)) destroy_enemy();
    else draw_looking(1, self.state ? 0x30 : 0x2F);
}

OBJECT(f_6_AC2D) {}
OBJECT(f_6_AC30) { begin_looper(11); }
OBJECT(f_6_AC54) { show_grenade_looper(); }
OBJECT(f_6_AC57) { loop(drop_grenade); show_grenade_looper(); }

static void show_egg_looper(void) { if (appears(15, 16, 16)) draw_looking(0, self.state ? 0x30 : 0x2F); }

OBJECT(f_6_AF2B) {}
OBJECT(f_6_AF2E) { begin_looper(15); }
OBJECT(f_6_AF52) { show_egg_looper(); }
OBJECT(f_6_AF55) { loop(drop_egg); show_egg_looper(); }

/* ---- 6E/6F: a bat: swings down at the player and up again ---- */
static void show_bat(void) {
    if (!appears(12, 16, 16)) return;
    attributes = is_negative(blocks_x()) ? 0x41 : 0x01;
    draw_shape(rd(0xADD1 + (frame_count >> 3 & 3)));
}

static void swing(void) {
    set_reach(0x80, 0x80);
    if (!self.state) {
        if (is_negative(blocks_y())) return;
        u8 x = blocks_x();
        if (size_of(x) >= 3 || next_random() & 0x1F) return;
        self.more = is_negative(x) ? 2 : -2;
        self.direction = 0x40;
        self.state++;
    }
    /* a half circle, or one twice as high */
    if (!(turn_further() & 0x7F) && is_negative(self.direction ^ self.more)) self.state = next_random() & 0x80 ? 2 : 1;
    self.speed_x = multiply_signed(cosine(self.direction), 36);
    self.speed_y = multiply_signed(sine(self.direction), self.state == 2 ? 36 : 74);
    self.speed_x += is_negative(blocks_x()) ? -4 : 4;
    move_x();
    stop_x();
    move_y();
    if (stop_y() && is_negative(self.speed_y)) self.state = 0;
}

OBJECT(f_6_ACEC) {}
OBJECT(f_6_ACEF) { begin_enemy(12); self.state = 0; }
OBJECT(f_6_ACF9) { show_bat(); }
OBJECT(f_6_ACFC) { swing(); show_bat(); }

/* ---- 70/71: floats up and lets itself fall ---- */
static void show_floater(void) { if (appears(13, 16, 16)) draw_looking(1, (frame_count >> 2 & 1) + 0x76); }

static void begin_floater(u8 kind) {
    begin_enemy(kind);
    self.direction = 0xB8;
    self.speed_y = 8;
    self.speed_x = self.state = 0;
    self.timer = 64;
}

OBJECT(f_6_ADD5) {}
OBJECT(f_6_ADD8) { begin_floater(13); }
OBJECT(f_6_ADF0) { show_floater(); }
OBJECT(f_6_ADF3) {
    set_reach(0x80, 0x80);
    if (!self.state) {
        if (!(frame_count & 7)) play_sound(0x45);
        move_and_bounce();
        if (HIT_X) turn_at_floor();
        if (!--self.timer) {
            self.state++;
            set_speed(29);
        }
    } else {
        fall(2);
        if (HIT_X) turn_at_floor();
        if (self.speed_y < 4) {         /* it has reached the highest place */
            self.speed_y = 4;
            self.state--;
            self.timer = 64;
        }
    }
    show_floater();
}

/* ---- 72/73: rolls to and fro between floor and ceiling ---- */
static void show_roller(void) {
    if (!appears(14, 16, 16)) return;
    attributes = 1;
    draw_shape(rd(0xAF23 + (self.direction >> 5 & 7)));
}

static void roll(void) {
    set_reach(0x80, 0x80);
    if (!self.state) {
        move_x();
        if (stop_x()) {
            self.state = 2;
        } else if (frame_count == self.type && next_random() != 0xFF) {
            self.speed_y = 8;
            if (!(next_random() & 0x80)) {
                self.more = -self.more;
                self.speed_y = -self.speed_y;
            }
            self.state = 1;
        }
        return;
    }
    if (self.state == 1) {
        move_y();
        stop_y();
    }
    if (turn_further() & 0x7F) return;
    if (self.state != 2 && next_random() & 3) return;
    self.state = 0;
    set_speed(16);
}

OBJECT(f_6_AE69) {}
OBJECT(f_6_AE6C) {
    begin_enemy(14);
    self.direction = next_random() & 0x80;
    set_speed(16);
    self.state = 0;
    self.more = 16;
}
OBJECT(f_6_AE86) { show_roller(); }
OBJECT(f_6_AE89) { roll(); show_roller(); }

/* ---- 76/77: bounces around and shoots at the player ---- */
static void show_eye(void) { if (appears(16, 16, 16)) draw_looking(1, self.state ? 0x6C : 0x6D); }

OBJECT(f_6_AFED) {}
OBJECT(f_6_AFF0) { begin_enemy(16); self.direction = next_random(); set_speed(20); self.more = 0; }
OBJECT(f_6_B004) { show_eye(); }
OBJECT(f_6_B007) {
    set_reach(0x80, 0x80);
    move_and_bounce();
    if (self.more) {
        self.more--;
        self.state = 0;
    } else {
        if (goes_to_player() && !is_negative(blocks_y()) && shoot_type_sometimes(0x3C)) self.more = 16;
        self.state = 1;
    }
    show_eye();
}

/* ---- 78/79: a mine that comes nearer and explodes at the player ---- */
static void show_mine(void) {
    if (!appears(17, 32, 32)) return;
    attributes = 1;
    draw_shape(rd(0xB157 + (frame_count >> 1 & 7)));
}

static void come_nearer(void) {
    if (!(frame_count & 0x3F)) choose_slope();
    u8 x = blocks_x();
    self.speed_x = is_negative(x) ? x - 32 : x + 32;
    if (!--self.timer) {                /* so it goes straight to the player */
        self.timer = self.more;
        self.speed_y += is_negative(blocks_y()) ? -1 : 1;
    }
    limit(&self.speed_y, 0x40);
    move();
    if (HIT_X) {
        self.state = 0;
        self.speed_y = 6;
        self.speed_x = is_negative(self.speed_x) ? 16 : -16;
    }
}

static void run_mine(void) {
    set_reach(0x80, 0x80);
    if (!blocks_x() && !blocks_y()) {
        remove_enemy();
        big_explosion();
    }
    if (self.state) {
        come_nearer();
        return;
    }
    move_y();
    stop_y();
    move_x();
    if (stop_x()) turn_back();
    if ((!self.speed_y && is_negative(blocks_y())) || !goes_to_player()) return;
    self.state = 1;
    self.speed_x = self.speed_y = 0;
    choose_slope();
    self.timer = 1;
}

OBJECT(f_6_B067) {}
OBJECT(f_6_B06A) { begin_enemy(17); self.state = self.speed_y = 0; go_to_player(16); }
OBJECT(f_6_B086) { show_mine(); }
OBJECT(f_6_B089) { run_mine(); show_mine(); }

/* ---- 4E-53: places outside the picture from which others come in ---- */
static void show_source(void) { if (!visible(16, 16)) wait_outside(); }

static void run_source(u8 frames, u8 chance, u8 speed, u8 type) {
    set_reach(0x80, 0x80);
    if (find_on_screen() && !(frame_count & frames) && !(next_random() & chance) && add_at_edge(speed)) {
        Object *o = (Object *)&objects[new_object];
        o->type = type;
        o->speed_y = 0;
        play_sound(0x24);
    }
    show_source();
}

OBJECT(f_6_B1F0) {}
OBJECT(f_6_B1F3) { begin_enemy(0x13); self.type = 0x4F; }
OBJECT(f_6_B1FD) { show_source(); }
OBJECT(f_6_B200) { run_source(0x1F, 0x60, 0x28, 0x7C); }
OBJECT(f_6_B28C) {}
OBJECT(f_6_B28F) { begin_enemy(0x14); self.type = 0x51; }
OBJECT(f_6_B299) { show_source(); }
OBJECT(f_6_B29C) { run_source(0x1F, 0x60, 0x28, 0x7D); }
OBJECT(f_6_B620) {}
OBJECT(f_6_B623) { begin_enemy(0x19); self.type = 0x53; }
OBJECT(f_6_B62D) { show_source(); }
OBJECT(f_6_B630) { run_source(0x3F, 0x41, 0x20, 0x87); }

/* 7C, 7D: they fly in waves */
static void show_flier(u8 kind, u8 colours, u16 shapes) {
    if (child_appears(kind)) draw_looking(colours, rd(shapes + (frame_count >> 1 & 3)));
}

static void fly_in_waves(u8 height) {
    set_reach(0x80, 0x80);
    self.speed_y = multiply_signed(sine(frame_count << 2), height);
    move_y();
    move_x();
}

OBJECT(f_6_B241) { show_flier(0x13, 0, 0xB288); }
OBJECT(f_6_B244) { fly_in_waves(40); show_flier(0x13, 0, 0xB288); }
OBJECT(f_6_B2DD) { show_flier(0x14, 1, 0xB324); }
OBJECT(f_6_B2E0) { fly_in_waves(32); show_flier(0x14, 1, 0xB324); }

/* 87: a fish; it does so in water */
static void show_fish(void) { if (child_appears(0x19)) draw_looking(1, (frame_count >> 3 & 1) + 0xA5); }

OBJECT(f_6_B671) { show_fish(); }
OBJECT(f_6_B674) {
    set_reach(0x80, 0x80);
    self.block = block_index();
    if ((blocks[self.block] & 0xC0) != 0x40) {
        remove_object();
        return;
    }
    self.speed_y = multiply_signed(sine(frame_count << 2), 8);
    move();
    if (HIT_X) turn_back();
    show_fish();
}

/* ---- 7E/7F: a gun that throws at the player when they are near ---- */
static void show_thrower(void) {
    if (!appears(0x15, 16, 24)) return;
    face(1);
    int throws = self.state && self.timer;
    if (throws) self.timer--;
    draw_shape(throws ? 0x71 : 0x70);
}

OBJECT(f_6_B328) {}
OBJECT(f_6_B32B) { begin_enemy(0x15); self.y -= 0x30; self.state = 0; }
OBJECT(f_6_B340) { show_thrower(); }
OBJECT(f_6_B343) {
    set_reach(0x80, 0xC0);
    self.speed_x = blocks_x();          /* only to look there */
    if (player_within(5, 5)) {
        self.state = 1;
        new_speed = (next_random() & 7) + 8;
        new_direction = is_negative(self.speed_x) ? 0x90 : 0xF0;
        if (shoot_type_sometimes(0x36)) self.timer = 9;
    } else {
        self.state = self.timer = 0;
    }
    show_thrower();
}

/* ---- 80/81: a jellyfish: pushes itself upwards in water and sinks ---- */
static void show_jellyfish(void) {
    if (!appears(0x16, 16, 16)) return;
    draw_looking(1, !self.timer ? 0x9E : self.timer < 32 ? 0x9D : (frame_count >> 2 & 1) + 0x9D);
}

OBJECT(f_6_B3D4) {}
OBJECT(f_6_B3D7) { begin_floater(0x16); }
OBJECT(f_6_B3EF) { show_jellyfish(); }
OBJECT(f_6_B3F2) {
    set_reach(0x80, 0x80);
    if (!self.state) {
        move();
        if (HIT_X) turn_at_floor();
        else if (HIT_Y) self.speed_y = 4;
        if (!--self.timer) {
            play_sound(0x46);
            self.state++;
            set_speed((next_random() & 7) + 32);
        }
    } else {
        accelerate(0, 1);
        move();
        stay_in_water();
        if (self.speed_y < 4) {
            self.speed_y = 4;
            self.state--;
            self.timer = 112;
        }
    }
    show_jellyfish();
}

/* ---- 82-84: a diver that follows the player; it sinks when it was shot ---- */
static void show_diver(void) {
    if (!visible(16, 8)) {
        remove_enemy();
        return;
    }
    if (enemy_dies(0x17)) {
        self.type++;
        self.timer = 64;
        self.speed_y = 0;
    }
    draw_looking(1, (frame_count >> 2 & 1) + 0x9F);
}

OBJECT(f_6_B485) {}
OBJECT(f_6_B488) { begin_enemy(0x17); self.speed_x = self.speed_y = 0; }
OBJECT(f_6_B494) { show_diver(); }
OBJECT(f_6_B497) {
    set_reach(0x80, 0x40);
    self.speed_y = halved(pixels_y(), 2);
    limit(&self.speed_y, 10);
    u8 x = pixels_x();
    self.speed_x = halved(x, 2);
    limit(&self.speed_x, size_of(x) < 64 ? 1 : 10);
    if (!blocks_y()) shoot_type_sometimes(0x3C);
    self.speed_y += multiply_signed(sine(frame_count << 5), 12);
    move_and_bounce();
    stay_in_water();
    show_diver();
}

static void show_sinking_diver(void) {
    if (!visible(16, 8)) remove_enemy();
    else if (!self.timer) destroy_enemy();
    else draw_looking(1, 0xA1);
}

OBJECT(f_6_B52B) { show_sinking_diver(); }
OBJECT(f_6_B52E) {
    set_reach(0x80, 0x40);
    self.timer--;
    if (!(frame_count & 1)) {
        accelerate(0, 1);
        move();
    }
    show_sinking_diver();
}

/* ---- 85/86: runs when the player is at the same height ---- */
static void show_runner(void) {
    if (appears(0x18, 16, 16)) draw_looking(1, self.state ? (frame_count >> 2 & 1) + 0xA3 : 0xA2);
}

static void run_runner(void) {
    set_reach(0x80, 0x80);
    if (!self.state) {
        if (blocks_y()) return;
        self.state++;
        go_to_player(40);
    } else if (self.state == 1) {
        if (!GROUND_BELOW) {
            self.state++;
            return;
        }
        move();
        if (HIT_X || !self.speed_x) self.state--;
    } else {                            /* it falls */
        accelerate(0, 1);
        limit(&self.speed_y, 32);
        move();
        if (HIT_X) self.speed_x = 0;
        else if (HIT_Y && !is_negative(self.speed_y)) self.state--;
    }
}

OBJECT(f_6_B569) {}
OBJECT(f_6_B56C) { begin_enemy(0x18); self.speed_x = self.speed_y = 0; self.state = 2; }
OBJECT(f_6_B57C) { show_runner(); }
OBJECT(f_6_B57F) { run_runner(); show_runner(); }

/* ---- 88/89: a wheeled gun: drives up to the player and stands still to shoot ---- */
static void show_rover(void) {
    if (!visible(24, 16)) {
        wait_outside();
        return;
    }
    if (enemy_dies(0x1A)) destroy_enemy();
    u8 y = screen_y;
    if (self.state) attributes = is_negative(blocks_x()) ? 0x01 : 0x41;
    else face(1);
    colour_when_hit();
    screen_y += 4;
    tile = (self.state ? 0 : frame_count >> 3 & 3) + 0xFC;
    draw_sprite();
    screen_y -= self.state ? 12 : 8;
    tile = 0xFB;
    draw_sprite();
    screen_y = y;
    draw_shape(0xB0);
}

static void drive(void) {
    fall(1);
    if (HIT_Y) self.speed_y = 0;
    if (self.more && --self.more) return;
    if (!blocks_y() && size_of(blocks_x()) == 5) self.state++;
}

static void stand_and_shoot(void) {
    if (!(frame_count & 0x4C) && !(next_random() & 3)) {
        int at = copy_object();
        if (at >= 0) {
            Object *shot = (Object *)&objects[at];
            shot->direction = (is_negative(blocks_x()) ? 0xA8 : 0xE8) + halved(next_random(), 4);
            shot->timer = 0x28;         /* its speed */
            shot->type = 0x46;
        }
    }
    if (frame_count == 0x55) {
        self.state--;
        self.more = 32;
        go_to_player(8);
        turn_back();
        self.speed_y = 0;
    }
}

OBJECT(f_6_B6D5) {}
OBJECT(f_6_B6D8) { begin_enemy(0x1A); go_to_player(8); self.state = 0; }
OBJECT(f_6_B6E5) { show_rover(); }
OBJECT(f_6_B6E8) {
    set_reach(0xC0, 0x80);
    if (self.state) stand_and_shoot();
    else drive();
    show_rover();
}

/* ---- 8A/8B: hides in the ground, throws, and runs away ---- */
/* self.timer is its shape */
static void show_hider(void) {
    if (!visible(16, 16)) {
        turn_back();
        wait_outside();
    } else if (enemy_dies(0x1B)) {
        destroy_enemy();
    } else {
        draw_looking(1, self.timer);
    }
}

static void run_away(void) {
    if (!(frame_count & 15)) play_sound(0x4C);
    self.timer = frame_count & 4 ? 0xA8 : 0xA9;
    fall(1);
    if (HIT_Y) self.speed_y = 0;
}

static void hide(void) {
    set_reach(0x80, 0x80);
    if (!self.state) {
        self.timer = 0xA7;
        if (!player_within(6, 2)) return;
        self.state++;
        self.more = 0;
        run_away();                     /* for one frame */
    } else if (self.state == 1) {
        self.more++;
        self.timer = self.more < 24 ? 0xA8 : 0xA9;
        if (self.more < 24) return;
        if (self.more == 48) {
            self.state++;
            self.speed_x = is_negative(blocks_x()) ? 16 : -16;
        } else {
            new_direction = halved(next_random(), 4) + 0xC0;
            new_speed = 0x20;
            shoot_type(0x36);
            self.timer = 0xAA;
        }
    } else {
        run_away();
    }
}

OBJECT(f_6_B823) {}
OBJECT(f_6_B826) { begin_enemy(0x1B); self.speed_x = self.speed_y = self.state = 0; }
OBJECT(f_6_B834) { show_hider(); }
OBJECT(f_6_B837) { hide(); show_hider(); }

/* ---- 90/91: the guard at the first gate ---- */
/* It has a table of its own, with the same four values as begin_enemy's. */
#define GUARD_VALUES 0xBC0E
enum { GUARD_ENERGY, GUARD_DAMAGE, GUARD_ITEM, GUARD_CHANCE, GUARD_GATE = 1 };

static void begin_guard(void) {
    guard_values = word(GUARD_VALUES);
    self.health = rd(guard_values + GUARD_ENERGY);
    self.blink = 0;
    self.block = block_index();
    self.type++;
}

OBJECT(f_6_BA79) {}
OBJECT(f_6_BA7C) {
    if (open_locks & GUARD_GATE) {
        remove_enemy();
        return;
    }
    clear_objects();
    game_mode |= MODE_GUARD;
    begin_guard();
}

static void leave_guard_item(void) {
    if (rd(guard_values + GUARD_CHANCE) >= (next_random() & 15)) return;
    int at = copy_object();
    objects[at < 0 ? LAST_ENEMY : at] = 0x2C;
}

/* -> it is destroyed; tile = 0 if it was hit */
static int guard_dies(void) {
    guard_values = word(GUARD_VALUES);
    int hit = hit_by_shot(rd(guard_values + GUARD_DAMAGE));
    tile = hit ? 0 : 0xFF;
    if (!hit || self.health) return 0;
    remove_enemy();
    remove_enemy();                     /* the original does it twice, too */
    leave_guard_item();
    self.type = 0x4C;
    return 1;
}

static void end_guard(void) {
    game_mode &= ~MODE_GUARD;
    chr_sprites = 0;
    let_go();
}

static void draw_guard_part(u8 number) {
    tile = number;
    draw_group(SQUARE);
}

static void show_guard(void) {
    chr_sprites = 5;
    if (!visible(32, 64)) {
        end_guard();
        return;
    }
    if (equipment & HAS_GUN_2) {
        if (guard_dies()) {
            open_locks |= GUARD_GATE;
            add_object(0x4C);
            forget_enemies();
            play_sound(0x32);
            end_guard();
            return;
        }
    } else {                            /* the first gun does nothing to it */
        tile = touches_shot(0x40) ? 0 : 0xFF;
    }
    if (!tile && !self.timer) {
        self.timer = 32;
        screen_y--;
        play_sound(0x31);
    }
    attributes = 0x42;
    colour_when_hit();
    screen_y -= 16;
    if (self.timer) self.timer--, draw_guard_part(rd(0xBB90 + (self.timer >> 2)));
    else draw_guard_part(0xB6);
    screen_y += 16;
    draw_guard_part(frame_count >= 0xA0 || frame_count & 4 ? 0xB8 : 0xBA);
    screen_y += 16;
    draw_guard_part(0xBC);
}

OBJECT(f_6_BA95) { show_guard(); }
OBJECT(f_6_BA98) {
    if (frame_count >= 0xA0 && !(frame_count & 15)) {
        new_direction = 8 - (next_random() & 0x1F);
        new_speed = 0x30;
        self.y += 0x100;
        shoot_type(0x48);
        self.y -= 0x100;
    }
    show_guard();
}

/* parts of the functions above */
ALSO(f_6_A3FB, f_6_A495, f_6_A4FE, f_6_A52A, f_6_A571, f_6_A5F6, f_6_A625, f_6_A661, f_6_A6D4, f_6_A710)
ALSO(f_6_A75A, f_6_A78F, f_6_A791, f_6_A7DE, f_6_A831, f_6_A833, f_6_A890, f_6_A8EB, f_6_A985, f_6_A9CE)
ALSO(f_6_A9F4, f_6_AA5C, f_6_AAC5, f_6_AB14, f_6_AB95, f_6_ABDC, f_6_AC01, f_6_AC03, f_6_AC53, f_6_ACC1)
ALSO(f_6_ACC3, f_6_ACF8, f_6_AD9A, f_6_ADEF, f_6_AE3A, f_6_AE85, f_6_AEF4, f_6_AEF6, f_6_AF51, f_6_AFC2)
ALSO(f_6_AFC4, f_6_B003, f_6_B03C, f_6_B085, f_6_B12C, f_6_B17F, f_6_B19C, f_6_B19E, f_6_B1CF, f_6_B1FC)
ALSO(f_6_B230, f_6_B232, f_6_B25D, f_6_B25F, f_6_B298, f_6_B2CC, f_6_B2CE, f_6_B2F9, f_6_B2FB, f_6_B33F)
ALSO(f_6_B3A0, f_6_B3EE, f_6_B448, f_6_B493, f_6_B4F9, f_6_B4FB, f_6_B548, f_6_B54A, f_6_B57B, f_6_B5EC)
ALSO(f_6_B62C, f_6_B660, f_6_B662, f_6_B6A9, f_6_B6E4, f_6_B778, f_6_B80D, f_6_B81C, f_6_B833, f_6_B8E0)
ALSO(f_6_B93A, f_6_B96A, f_6_B9B1, f_6_BA34, f_6_BA94, f_6_BAC0, f_6_BB69, f_6_BB6E, f_6_BB7E, f_6_BB83)
ALSO(f_6_BB98, f_6_BBA9, f_6_BBB8, f_6_BBE6)
