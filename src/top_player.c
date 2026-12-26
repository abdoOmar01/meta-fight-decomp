/* The pilot seen from above, what they shoot, and the roofs that hide them. */
#include "game.h"
#include "funcs.h"

#define HERE blocks[self.block]
#define SOLID 0x80
#define COVERS 0x04
#define DOOR 0x08
#define LEAVES 0x38                     /* these bits are DOOR alone: here the pilot leaves the base */
enum { UP, RIGHT, DOWN, LEFT };         /* self.direction & 3 */

OBJECT(f_3_819A) {}
OBJECT(f_3_819D) { wait_for_picture(); }
ALSO(f_3_81D1)

/* ---- roofs ---- */
/* Sprites cannot go behind the background. So a black sprite covers the pilot where a
 * roof would. */
enum { ROOF_SHAPES = 0x8C5D };

static void draw_roof_here(void) {
    find_on_screen();
    attributes = 0;
    u8 blink = self.blink;
    self.blink = 0;
    source = word(ROOF_SHAPES);
    draw_shape_of(0);
    self.blink = blink;
}

typedef struct { u16 x, y; u8 block, screen_x_, screen_y_; } Place;
static Place place(void) { return (Place){self.x, self.y, self.block, screen_x, screen_y}; }
static void go_back(Place p) {
    self.x = p.x;
    self.y = p.y;
    self.block = p.block;
    screen_x = p.screen_x_;
    screen_y = p.screen_y_;
}

static int roof(u8 at) { return (blocks[at] & 0x14) == COVERS; }

/* the row of blocks from here on -> it has a roof, which is drawn */
static int draw_roof_row(u8 at) {
    int row = roof(at) << 2 | roof(at + 1) << 1 | roof(at + ((self.x & 0xFF) >= 0x90 ? 2 : 1));
    if (!(row & 5)) return 0;
    switch (row) {
    case 4: self.x -= 0x100;            /* only the left one: its right edge is here */
    case 6: set_x(0x80); break;
    case 1: self.x += 0x100;
    case 3: self.x += 0x100; set_x(0); break;
    }
    set_y(0);
    draw_roof_here();
    return 1;
}

void draw_roof(void) {
    if (game_mode & MODE_BOSS) return;
    Place old = place();
    self.block -= ((self.x & 0xFF) < 0xC0) + ((self.y & 0xFF) < 0xC0 ? 2 : 1) * ROW;
    self.x -= 0xC0;
    self.y -= 0xC0;
    if (!draw_roof_row(self.block + ROW) && (self.y & 0xFF) >= 0x10) {
        self.y += 0x100;
        draw_roof_row(self.block + 2 * ROW);
    }
    go_back(old);
}

/* In a doorway to the side, or up and down. -> the pilot can be seen */
static int draw_side_lintel(void) {
    Place old = place();
    self.block -= (self.x & 0xFF) < 0xC0;
    self.x -= 0xC0;
    int covered = HERE & COVERS;
    if ((self.x & 0x3FF) < 0x280) {
        go_back(old);
        return !covered;
    }
    u8 column = self.x >> 8;
    self.x = covered ? ((column & 0xFC) | 2) << 8 | 0x80 : ((column + 2) & 0xFC) << 8;
    self.y -= 0x1C0;
    draw_roof_here();
    go_back(old);
    return 1;
}

static int draw_lintel(void) {
    Place old = place();
    self.block -= ((self.y & 0xFF) < 0xC0 ? 2 : 1) * ROW;
    self.y -= 0x1C0;
    int covered = HERE & COVERS;
    if (self.y & 0x200) {
        go_back(old);
        return !covered;
    }
    u8 row = (self.y >> 8) & 0xFE;
    self.y = (u8)(covered ? row : row + 2) << 8;
    self.x -= 0xC0;
    draw_roof_here();
    go_back(old);
    return 1;
}

/* ---- the picture ---- */
enum { WALK = 0x8503, DEATH = 0x814C, SHAPE_DEATH = 0x1B };

static void draw_player(void) {
    u8 way = self.direction & 3;
    attributes = way == RIGHT ? 0x40 : 0;
    tile = (way == LEFT ? RIGHT : way) * 3;
    if (pad_direction && !brightness_step && self.health) tile += rd(WALK + (frame_count >> 3 & 3));
    draw_shape(tile);
}

static void show_player(void) {
    object_width = 24;
    object_height = 16;
    centre_camera();
    if (!find_on_screen()) return;
    u8 power = place_shot(0x7F);
    if (power & 0x80 && !self.blink && (power &= 0x7F)) {
        play_sound(0x1E);
        if (self.health < power) self.blink = 0x40;
        else if (self.health > power) self.blink = 0x20;
        self.health = self.health > power ? self.health - power : 0;
    }
    u8 blink = self.blink;
    self.blink = 0;
    draw_roof();
    self.blink = blink;
    if (blink && gun_power) gun_power--;        /* every hit costs power of the gun */
    draw_player();
}

/* ---- the end ---- */
static int time_goes_by(void) {
    if (self.timer != 0xFF) self.timer++;
    if (self.timer == 0xA0) leave_with(GO_ON_AFTER_DEATH);
    return self.timer;
}

static void die(void) {
    visible(24, 16);
    attributes = 0;
    draw_roof();
    int step = time_goes_by() >> 2;
    draw_shape(rd(DEATH + (step < 24 ? step : 23)) + SHAPE_DEATH);
}

static void drown(void) {
    visible(24, 16);
    attributes = 1;
    if (time_goes_by() >= 0x20) return;
    tile = (self.timer >> 2 & 0xFE) + 0xD0;
    draw_group(WIDE_3);
}

OBJECT(f_3_8112) { die(); }
OBJECT(f_3_8115) { die(); }
OBJECT(f_3_8164) { drown(); }
OBJECT(f_3_8167) { drown(); }

/* ---- through a door into the next room ---- */
/* Where the next room is on the same picture, the pilot only walks on. Otherwise
 * the camera follows in between. */
enum { TYPE_DIES = 4, TYPE_DROWNS, TYPE_GOES_OUT = 0x84, TYPE_CAMERA_GLIDES, TYPE_COMES_IN };
enum { WAY_ON = 0x8223, WAY_OUT = 0x8233, WAY_IN = 0x82A2,              /* frames for each direction */
       DOOR_SPEEDS_X = 0x8237, DOOR_SPEEDS_Y = 0x823B, DOOR_STEPS_X = 0x827B, DOOR_STEPS_Y = 0x8283 };

static void show_in_door(void) {
    centre_camera();
    if (!visible(24, 16)) return;
    if (self.direction & 1 ? draw_side_lintel() : draw_lintel()) draw_player();
}

static int in_the_middle(u16 at, u16 camera) {
    u8 blocks_in = (u16)(at - camera) >> 8 & 0x7F;
    return blocks_in >= 3 && blocks_in < 13;
}

static u8 rounded(u8 at) { return (at + 0x20) & 0xC0; }

static void go_through_door(u8 way) {
    self.direction = way;
    forget_shot();
    self.speed_x = rd(DOOR_SPEEDS_X + way);
    self.speed_y = rd(DOOR_SPEEDS_Y + way);
    if (in_the_middle(self.x, camera_x) && in_the_middle(self.y, camera_y)) {
        camera_x = (camera_x & 0xFF00) | rounded(camera_x);
        camera_y = (camera_y & 0xFF00) | rounded(camera_y);
        self.timer = rd(WAY_ON + way);
        self.type = TYPE_COMES_IN;
    } else {
        self.timer = rd(WAY_OUT + way);
        self.type = TYPE_GOES_OUT;
    }
    show_in_door();
}

static void move_both(void) {
    move_y();
    move_x();
}

OBJECT(f_3_823F) { show_in_door(); }
OBJECT(f_3_8242) {
    set_reach(0xC0, 0x80);
    move_both();
    if (--self.timer) {
        show_in_door();
        return;
    }
    self.type++;
    self.x += word(DOOR_STEPS_X + self.direction * 2);
    self.y += word(DOOR_STEPS_Y + self.direction * 2);
    self.block = block_index();
}

OBJECT(f_3_828B) {}
OBJECT(f_3_828E) {
    if (!glide()) {
        self.type++;
        self.block = block_index();
        self.timer = rd(WAY_IN + self.direction);
    }
    scroll_to_camera();
}

OBJECT(f_3_82A6) { show_in_door(); }
OBJECT(f_3_82A9) {
    set_reach(0xC0, 0x80);
    move_both();
    if (!--self.timer) {
        self.type = TYPE_PLAYER;
        save_checkpoint();
    }
    show_in_door();
}
ALSO(f_3_8278, f_3_82BF, f_3_82C2, f_3_82C4)

/* ---- the buttons ---- */
/* tables with a value for each of the 9 pad_directions */
enum { WALK_X = 0x8447, WALK_Y = 0x8450, SLIDE_X = 0x8459, SLIDE_Y = 0x8462, FASTEST_SLIDE = 0x20 };
enum { TYPE_SHOT = 6, TYPE_FORKED_SHOT = 9, TYPE_WAVE_SHOT = 12, TYPE_GRENADE = 15 };

/* A throws a grenade, B shoots; what comes depends on how good the gun is */
static void shoot_or_throw(void) {
    if (!(pressed_once[0] & (BUTTON_A | BUTTON_B))) return;
    gun_strength = gun_power >> 5;
    int at = free_slot(1, 5);
    if (at < 0) return;
    objects[at] = pressed_once[0] & BUTTON_A ? TYPE_GRENADE
        : gun_strength < 4 ? TYPE_SHOT : gun_strength < 6 ? TYPE_FORKED_SHOT : TYPE_WAVE_SHOT;
    copy_to(at);
}

/* A door is two blocks wide: is the pilot in front of its middle? */
static int lines_up(u16 at) { return !((at >> 1 ^ at) & 0x80); }

static void hurt_by_water(void) {
    if (HERE & 0x04) {                  /* deep */
        self.type = TYPE_DROWNS;
        self.timer = sound_cue = 0;
        play_sound(0x49);
        clear_shots();
        return;
    }
    self.blink = 0x20;
    play_sound(0x1E);
    self.health = self.health >= 0x20 ? self.health - 0x20 : 0;
}

/* -> the pilot goes through a door */
static int walk_x(void) {
    move_x();
    if (!stop_x() || !self.speed_x) return 0;
    int left = self.speed_x & 0x80;
    if (game_mode & MODE_BOSS || !lines_up(self.y) || !(blocks[(u8)(self.block + (left ? -1 : 1))] & DOOR)) {
        self.speed_x = 0;
        return 0;
    }
    if (self.y & 0x80) {
        self.y += 0x100;
        self.block += ROW;
    }
    set_y(0);
    go_through_door(left ? LEFT : RIGHT);
    return 1;
}

static int walk_y(void) {
    move_y();
    if (!stop_y() || !self.speed_y) return 0;
    int up = self.speed_y & 0x80;
    if (game_mode & MODE_BOSS || !lines_up(self.x) || !(blocks[(u8)(self.block + (up ? -ROW : ROW))] & DOOR)) {
        self.speed_y = 0;
        return 0;
    }
    if (self.x & 0x80) {
        self.x += 0x100;
        self.block++;
    }
    set_x(0);
    go_through_door(up ? UP : DOWN);
    return 1;
}

static void run_player(void) {
    set_reach(0xC0, 0x80);
    clear_block();
    if (!self.health) {
        if (!self.blink) {
            self.type = TYPE_DIES;
            self.timer = 0;
            game_mode |= MODE_DYING;
            clear_shots();
            play_sound(0x51);
        }
        show_player();
        return;
    }
    if (!self.blink && in_water(HERE)) {
        hurt_by_water();
        if (self.type == TYPE_DROWNS) {
            show_player();
            return;
        }
    }
    u8 before = tile = HERE & LEAVES;
    read_direction();
    if ((HERE & 0x14) == 0x14) {        /* ice */
        self.speed_x += rd(SLIDE_X + pad_direction);
        self.speed_y += rd(SLIDE_Y + pad_direction);
        limit(&self.speed_x, FASTEST_SLIDE);
        limit(&self.speed_y, FASTEST_SLIDE);
    } else {
        self.speed_x = rd(WALK_X + pad_direction);
        self.speed_y = rd(WALK_Y + pad_direction);
    }
    if (walk_x() || walk_y()) return;
    /* A held: the pilot goes on looking the same way */
    if (!(held[0] & BUTTON_A) && pad_direction & 1) self.direction = pad_direction >> 1;
    shoot_or_throw();
    if (before != DOOR && (HERE & LEAVES) == DOOR) leave_with(GO_THROUGH_DOOR);
    show_player();
}

OBJECT(f_3_82E1) { show_player(); }
OBJECT(f_3_82E4) { run_player(); }
ALSO(f_3_8444, f_3_846B, f_3_84C1, f_3_8507)
ALSO(f_3_8A67, f_3_8AC8, f_3_8AC9, f_3_8ADE, f_3_8AF6, f_3_8B45, f_3_8B52, f_3_8B53, f_3_8BCC, f_3_8C43)

/* ---- shots ---- */
/* tables with a value for each direction; the one for y begins one earlier than that for x */
enum { MUZZLES_X = 0x856A, MUZZLES_Y = 0x8572, SHOT_TURNS = 0x85F6, SHOT_TILES = 0x85FA, LONG_SHOT_SHAPES = 0x85AF,
       SHOT_SPEEDS = 0x8644, FORK_WAYS = 0x8715, WAVE_SPEEDS = 0x87BF, GRENADE_SPEEDS = 0x88E1,
       BLAST_TILES = 0x89CE, BLAST_TURNS = 0x89C9, SPARK_TILES = 0x8A30, SPARK_TURNS = 0x8A2B };
#define STRONGEST 7

static void leave_muzzle(void) {
    self.direction &= 3;
    self.x += word(MUZZLES_X + self.direction * 2);
    self.y += word(MUZZLES_Y + self.direction * 2);
    self.block = block_index();
}

static void set_speeds(u16 table) {
    self.speed_x = rd(table + 1 + self.direction);
    self.speed_y = rd(table + self.direction);
}

void blast(void) {
    play_sound(0x28);
    add_object(0x12);
}

void small_blast(void) {
    play_sound(0x28);
    add_object(0x14);
}

static void hit_wall(void) {
    if (!(HERE & SOLID)) return;
    if (HERE >= 0xC0) remove_block();
    blast();
    remove_shot();
}

static int is_gone(void) {
    if (self.type) return 0;
    forget_shot();
    return 1;
}

static void draw_long_shot(void) {
    source = word(LONG_SHOT_SHAPES);
    if (!visible(16, 16) || place_shot(1) & 0x80) {
        remove_shot();
        return;
    }
    if (is_cover(HERE)) return;
    screen_y -= 9;
    attributes = 0;
    draw_shape_of(self.direction);
}

static void draw_shot(u8 way) {
    if (is_cover(HERE)) return;
    attributes = rd(SHOT_TURNS + way);
    if (gun_strength == STRONGEST) attributes |= 2;
    tile = rd(SHOT_TILES + way);
    screen_y -= 9;
    draw_sprite();
}

static void show_simple_shot(void) {
    if (!visible(16, 16) || place_shot(1) & 0x80) remove_shot();
    else draw_shot(self.direction);
}

/* 6-8: straight on, not far */
OBJECT(f_3_85FE) {}
OBJECT(f_3_8601) {
    if (object_slot >= 4 || (gun_strength < 2 && object_slot >= 3)) {
        remove_object();
        return;
    }
    leave_muzzle();
    set_speeds(SHOT_SPEEDS);
    self.timer = 3;
    self.type++;
    play_sound(0x1A);
}
ALSO(f_3_8640)

OBJECT(f_3_8649) { show_simple_shot(); }
OBJECT(f_3_864C) {
    set_reach(0x80, 0x80);
    if (!--self.timer) {
        if (!gun_strength) self.timer = 10;     /* otherwise 256 frames */
        self.type++;
    }
    show_simple_shot();
}
OBJECT(f_3_866A) { show_simple_shot(); }
OBJECT(f_3_866D) {
    set_reach(0x40, 0x40);
    move_y_twice();
    move_x_twice();
    hit_wall();
    if (is_gone()) return;
    if (!--self.timer) remove_shot();
    else show_simple_shot();
}
ALSO(f_3_8541, f_3_857A, f_3_85CB, f_3_8662, f_3_8682, f_3_869A, f_3_869D, f_3_86B1)

/* 9-11: in a spiral, to the left or right by turns */
OBJECT(f_3_86BB) {}
OBJECT(f_3_86BE) {
    if (object_slot == 1) {
        self.type = TYPE_SHOT;
        return;
    }
    if (object_slot >= 5) {
        remove_object();
        return;
    }
    leave_muzzle();
    self.speed_x = self.speed_y = 0;
    self.timer = 3;
    self.type++;
    play_sound(0x1B);
}

static void show_long_shot(void) {
    object_width = object_height = 16;
    draw_long_shot();
}

OBJECT(f_3_86E5) { show_long_shot(); }
OBJECT(f_3_86E8) {
    set_reach(0x40, 0x40);
    if (--self.timer) {
        show_long_shot();
        return;
    }
    self.type++;
    self.timer = 4;                     /* how much it turns per frame */
    self.state = 0x20;
    self.health = 0;                    /* it lasts 256 frames */
    self.direction = rd(FORK_WAYS + self.direction);
}

static void show_spiral_shot(void) {
    if (!visible(16, 16)) {
        remove_shot();
        return;
    }
    place_shot(1);
    draw_shot((u8)(self.direction + 0x60) >> 6);
}

OBJECT(f_3_8719) { show_spiral_shot(); }
OBJECT(f_3_871C) {
    set_reach(0x40, 0x40);
    hit_wall();
    if (is_gone()) return;
    if (!--self.health) {
        remove_shot();
        return;
    }
    if (gun_strength & 1) move_both();
    move_y_twice();
    move_x_twice();
    if (!(frame_count & 1) && !--self.state) {
        self.state = 0x18;
        if (!--self.timer) self.timer = 1;
    }
    self.direction += object_slot & 1 ? -self.timer : self.timer;
    self.speed_x = sine_32(self.direction + 0x40);
    self.speed_y = sine_32(self.direction);
    show_spiral_shot();
}
ALSO(f_3_86E4, f_3_870A, f_3_876C, f_3_8792)

/* 12-14: in waves; the strongest goes through walls and enemies */
OBJECT(f_3_8795) {}
OBJECT(f_3_8798) {
    leave_muzzle();
    set_speeds(WAVE_SPEEDS);
    self.timer = 3;
    self.type++;
    play_sound(gun_power == STRONGEST ? 0x4F : 0x1C);
}

OBJECT(f_3_87C4) { show_long_shot(); }
OBJECT(f_3_87C7) {
    set_reach(0x80, 0x80);
    if (!--self.timer) {
        self.timer = frame_count << 4;
        self.state = 0x30;
        self.type++;
    }
    show_long_shot();
}

/* a speed or place in 1/16 blocks */
static u16 sixteenths(u8 n) {
    u16 at = (s8)n * 16;
    tile = at >> 8;
    return at;
}

OBJECT(f_3_87EC) {}
OBJECT(f_3_87EF) {
    if (gun_strength == STRONGEST) {
        move_y_twice();
        move_x_twice();
    } else {
        move_both();
    }
    self.state -= 2;                    /* the waves become longer */
    if (self.state < 3) self.state = 3;
    self.timer += self.state;
    u16 x = self.x, y = self.y;
    if (self.direction & 1) self.y += sixteenths(sine_32(self.timer));
    else self.x += sixteenths(sine_32(self.timer + 0x40));
    self.block = block_index();
    hit_wall();
    if (gun_strength == STRONGEST) self.type = TYPE_WAVE_SHOT + 2;
    if (!self.type) return;
    if (!visible(8, 8)) {
        remove_shot();
        return;
    }
    self.x = x;
    self.y = y;
    if (place_shot(2) & 0x80 && gun_strength < STRONGEST) remove_shot();
    else draw_shot(self.direction);
}
ALSO(f_3_87BE, f_3_87E1, f_3_889C)

/* 15-17: a grenade: it hops, and explodes when it lies on the ground */
OBJECT(f_3_88B5) {}
OBJECT(f_3_88B8) {
    self.direction &= 3;
    set_speeds(GRENADE_SPEEDS);
    self.speed_x += player.speed_x;
    self.speed_y += player.speed_y;
    self.timer = 3;                     /* upwards */
    self.state = 8;                     /* height */
    self.type++;
    play_sound(0x35);
}

static void show_grenade(void) {
    if (!visible(16, 16)) {
        remove_shot();
        return;
    }
    if (!is_cover(HERE)) {
        attributes = 0;
        tile = 0x4C;                    /* shadow */
        draw_sprite();
    }
    screen_y = screen_y >= self.state ? screen_y - self.state : 0xF0;
    tile = 0x3C;
    draw_sprite();
}

OBJECT(f_3_88E6) { show_grenade(); }
OBJECT(f_3_88E9) {
    set_reach(0x40, 0x40);
    move_y_twice();
    move_x_twice();
    if (self.direction & 1 ? stop_x() : stop_y()) self.speed_x = self.speed_y = 0;
    self.timer--;
    self.state += (s8)self.timer >> 1;
    if (self.state & 0x80) {
        self.type = 0x11;
        self.timer = 9;
        return;
    }
    show_grenade();
}

static void scatter(u8 *at) { *at += (next_random() & 0x1F) - 16; }

static void show_grenade_blast(void) {
    if (!visible(24, 24)) {
        remove_shot();
        return;
    }
    place_shot(2);
    u8 step = self.timer >> 1;
    if (is_cover(HERE) || !rd(BLAST_TILES + step)) return;
    tile = rd(BLAST_TILES + step);
    attributes = rd(BLAST_TURNS + step);
    screen_y -= 6;
    draw_group(WIDE_2);
    u8 x = screen_x, y = screen_y;
    scatter(&x);
    scatter(&y);
    screen_x = x;
    screen_y = y;
    attributes = 0;
    tile = time & 1 ? 0x5C : 0x5A;
    if (time & 1) draw_sprite();
    else draw_group(MIRRORED_2);
}

OBJECT(f_3_8956) { show_grenade_blast(); }
OBJECT(f_3_8959) {
    if (--self.timer & 0x80) remove_shot();
    else show_grenade_blast();
}
ALSO(f_3_88E0, f_3_8918, f_3_8960)

/* ---- explosions ---- */
OBJECT(f_3_89D3) { blast(); }
OBJECT(f_3_89DD) { small_blast(); }

static void begin_blast(u8 frames) {
    self.timer = frames;
    self.type++;
}

OBJECT(f_3_89E7) { begin_blast(9); }
OBJECT(f_3_89EA) { begin_blast(9); }
OBJECT(f_3_8A35) { begin_blast(3); }
OBJECT(f_3_8A38) { begin_blast(3); }

static void show_blast(void) {
    if (!visible(24, 24)) {
        remove_object();
        return;
    }
    u8 step = self.timer >> 1;
    if (!rd(SPARK_TILES + step)) return;
    tile = rd(SPARK_TILES + step);
    attributes = rd(SPARK_TURNS + step);
    screen_y -= 6;
    draw_group(WIDE_2);
}

OBJECT(f_3_89F1) { show_blast(); }
OBJECT(f_3_89F4) {
    set_reach(0x80, 0x80);
    if (--self.timer & 0x80) remove_object();
    else show_blast();
}

static void show_small_blast(void) {
    if (!visible(24, 24)) {
        remove_object();
        return;
    }
    attributes = 0;
    draw_shape(self.timer >= 2 ? 0x51 : 0x52);
}

OBJECT(f_3_8A3F) { show_small_blast(); }
OBJECT(f_3_8A42) {
    if (--self.timer & 0x80) remove_object();
    else show_small_blast();
}
ALSO(f_3_8A00, f_3_8A28, f_3_8A46, f_3_8A64)

/* ---- items ---- */
enum { ITEM_TILES = 0x8D6A, ITEM_COLOURS = 0x8D73, ITEM_VARIABLES = 0x8D7C, ITEM_VALUES = 0x8D90 };

static void begin_item(u8 kind) {
    self.state = kind;
    self.type = 0x23;
    self.timer = 0xFF;
    self.block = block_index();
}

OBJECT(f_3_8C77) { begin_item(0); }
OBJECT(f_3_8C7A) { begin_item(0); }
OBJECT(f_3_8C7E) { begin_item(1); }
OBJECT(f_3_8C81) { begin_item(1); }
OBJECT(f_3_8C85) { begin_item(2); }
OBJECT(f_3_8C88) { begin_item(2); }
OBJECT(f_3_8C8C) { begin_item(3); }
OBJECT(f_3_8C8F) { begin_item(3); }
OBJECT(f_3_8C93) { begin_item(4); }
OBJECT(f_3_8C96) { begin_item(4); }
OBJECT(f_3_8C9A) { begin_item(5); }
OBJECT(f_3_8C9D) { begin_item(5); }
OBJECT(f_3_8CA1) { begin_item(6); }
OBJECT(f_3_8CA4) { begin_item(6); }
OBJECT(f_3_8CA8) { begin_item(7); }
OBJECT(f_3_8CAB) { begin_item(7); }
OBJECT(f_3_8CAF) { begin_item(8); }
OBJECT(f_3_8CB2) { begin_item(8); }

static void show_item(void) {
    if (!visible(16, 16)) {
        wait_outside();
    } else if (touches_player(0)) {
        take_item(ITEM_VARIABLES, ITEM_VALUES);
    } else if (self.timer >= 32 || !(time & 1)) {
        tile = rd(ITEM_TILES + self.state);
        u8 colours = rd(ITEM_COLOURS + self.state);
        attributes = colours == 4 ? time >> 1 & 3 : colours;
        draw_group(WIDE_2);
    }
}

OBJECT(f_3_8CC3) { if (!(HERE & SOLID)) show_item(); }
OBJECT(f_3_8CC6) {
    if (HERE & SOLID) return;
    if (!(frame_count & 3) && !--self.timer) remove_enemy();
    else show_item();
}
ALSO(f_3_8CB6, f_3_8CE0, f_3_8D1A, f_3_8D67)

/* 16-19: what flying enemies leave: energy, and fuel for hovering */
static void fill(volatile u8 *what) {
    *what = *what > 0xEF ? 0xFF : *what + 0x10;
    remove_object();
}

static void show_capsule(int fuel) {
    if (!visible(16, 16)) {
        remove_object();
    } else if (touches_player(0x80)) {
        if (fuel) fill(&hover_fuel);
        else fill(&player.health);
    } else {
        attributes = 3;
        tile = 0x2A;
        draw_sprite();
    }
}

OBJECT(f_3_A80C) {}
OBJECT(f_3_A80F) { self.type = 0x17; }
OBJECT(f_3_A814) { show_capsule(0); }
OBJECT(f_3_A817) { set_reach(0x80, 0x80); show_capsule(0); }
OBJECT(f_3_A844) {}
OBJECT(f_3_A847) { self.type = 0x19; }
OBJECT(f_3_A84C) { show_capsule(1); }
OBJECT(f_3_A84F) { set_reach(0x80, 0x80); show_capsule(1); }
ALSO(f_3_A813, f_3_A81F, f_3_A84B, f_3_A857)
