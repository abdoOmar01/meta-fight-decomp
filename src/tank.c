/* The tank, seen from the side. */
#include "game.h"
#include "funcs.h"

/* self.state on the ground; on walls it says which corner comes next */
enum { STANDS, JUMPS, IN_AIR, LANDS };
#define left_right (held[0] & (BUTTON_LEFT | BUTTON_RIGHT))
#define BLOCK(distance) blocks[(u8)(self.block + (distance))]
#define SOLID 0x80
#define WATER 0x40
#define CLIMBER (UP_WALLS | UP_CEILINGS)
#define LEFT (self.direction & 0x80)

/* ---- its state ---- */
static int check_water(void) { return under_water = BLOCK(0) & WATER ? 0x80 : 0; }

/* Area 13 has ground on which it slides. */
u8 on_ice(void) { return area == 13 && self.state != IN_AIR && (BLOCK(ROW) & 3) != 1 ? 0xFF : 0; }

static void hurt(void) {
    if (self.blink) {
        forget_shot();
        return;
    }
    if (!self.health) {
        if (self.type != TYPE_TANK || self.state != STANDS) {
            self.blink++;
        } else {
            clear_objects();
            self.type = TYPE_TANK_EXPLODES;
            game_mode |= MODE_DYING;
            self.timer = hover_starts = hovering = 0;
        }
        forget_shot();
        return;
    }
    u8 power = place_shot(0x7F);
    if (power & 0x80) {
        if (power & 0x7F) slow_down();
    } else {
        if (!in_water(BLOCK(0))) return;
        power = 0x40;
    }
    power &= 0x7F;
    if (!power) return;
    self.type = TYPE_TANK;
    self.state = IN_AIR;
    self.blink = 32;
    self.health = self.health >= power ? self.health - power : 0;
    play_sound(0x3C);
}

/* ---- the picture ---- */
enum { BODY = 0x20, BODY_ON_WALL = 0x26, WHEELS = 0x1C, AIMS_UP = 0x25, AIMS_UP_ON_WALL = 0x2B, HALF_OPEN = 0x32,
       BODY_STARTS = 0x2E, BODY_SINKS = 0x2C, BODY_HOVERS = 0x7A };

/* The wheels come closer together while the turret goes up (turret 0-12). */
static int wheels_in(void) { return turret >> 1 & 6; }

static void draw_wheels(u8 *across, u8 turn) {
    *across += (turret >> 2) - 8;
    draw_shape(WHEELS + (turn & 3));
    *across += 16 - wheels_in();
    draw_shape(WHEELS + ((turn + 1) & 3));
}

static u8 body_turn(void) { return self.direction >> 2 & 3; }

static void draw_turret_up(u8 shape, u8 left, u8 right) {
    attributes = LEFT ? left : right;
    draw_shape(turret >> 2 == 3 ? shape - 1 : shape);
}

/* at screen_x, screen_y */
void draw_tank(void) {
    u8 x = screen_x, y = screen_y;
    screen_y += 4;
    attributes = 0;
    if (hover_starts) {
        draw_shape(BODY_STARTS);
    } else if (hovering == 1) {
        draw_shape(BODY_SINKS);
    } else if (hovering) {
        screen_y--;
        draw_shape(BODY_HOVERS + (time >> 1 & 1));
    } else {
        if (player_kind) {
            self.state &= 3;
            if (self.state == IN_AIR) screen_y += self.speed_y & 0x80 ? 3 : -1;
        }
        if (player_kind && (slippery || self.state == IN_AIR)) {
            if (time & 1) {
                if (left_right == BUTTON_RIGHT) wheel_turn++;
                else if (left_right == BUTTON_LEFT) wheel_turn--;
            }
        } else {
            wheel_turn = (u8)(((camera_x & 0xFF) >> 4) + screen_x) >> 2 & 3;
        }
        draw_wheels(&screen_x, wheel_turn);
    }
    screen_x = x;
    screen_y = y + 4 - 1 - wheels_in();
    if (squats) screen_y += 2;
    else if (!self.state && self.speed_x && player_kind && !slippery && !(wheel_turn & 2)) screen_y++;
    if (turret) {
        draw_turret_up(AIMS_UP, 0, 0x40);
    } else if (boarding) {
        attributes = self.direction >> 1 & 0x40;
        draw_shape(HALF_OPEN);
    } else {
        attributes = 0;
        draw_shape(BODY + body_turn());
    }
}
ALSO(f_6_9504, f_6_9506)

static void begin_picture(u8 width, u8 height) {
    visible(width, height);
    hurt();
}

static void show_tank(void) {
    follow_camera();
    begin_picture(24, 16);
    draw_tank();
}

/* ---- driving ---- */
/* Left and right change speed_x, also on walls and ceilings: there it stands for the way along them. */
static void steer(void) {
    if (!self.health) return;
    read_direction();
    if (!self.state && slippery && time & 3) return;
    int by = left_right == BUTTON_RIGHT ? 1 : left_right == BUTTON_LEFT ? -1 : 0;
    if (!by) {
        if (!self.state && self.speed_x) self.speed_x += self.speed_x & 0x80 ? 1 : -1;
        return;
    }
    self.direction = by > 0 ? self.direction & 0x7F : self.direction | 0x80;
    self.speed_x += !self.state && !(under_water & 0x80) ? 2 * by : by;
    limit(&self.speed_x, under_water & 0x80 ? 8 : 24);
}

/* The body turns around, the turret goes up and down. shot_x, shot_y = where shots
 * begin -> their direction: 0 up, 1 right, 3 left. */
static u8 turn(void) {
    u8 way = LEFT ? 3 : 1;
    if (LEFT) { if (self.direction & 0x0F) self.direction--; }
    else if ((self.direction & 0x0F) != 0x0F) self.direction++;
    if (turret >= 8) way = 0;
    if (held[0] & BUTTON_UP) { if (++turret > 12) turret = 12; }
    else if (--turret & 0x80) turret = 0;
    shot_x = turret >= 8 ? 0x50 : 0x90;
    shot_y = 0xA0;
    if (!LEFT) shot_x = -shot_x;
    return way;
}

static void falls_off(void) {
    self.state = IN_AIR;
    self.type = TYPE_TANK;
    show_tank();
}

static void enter_door(void) {
    align_camera();
    turret = self.timer = slippery = 0;
    self.type = LEFT ? TYPE_TANK_DOOR_LEFT : TYPE_TANK_DOOR_RIGHT;
    show_tank();
}

/* ---- corners ---- */
/* On the way around a corner it only follows a list: 8 speeds x, 8 speeds y, then
 * for each of the 4 directions the type that it is afterwards, and 2 speeds. */
typedef struct { u8 type, shape; u16 list; } Corner;
static const Corner
    outer_side = {TYPE_TANK_CORNER, 0x3A, 0x8B0F},      /* from the ground or a ceiling to a wall */
    outer_wall = {TYPE_TANK_CORNER + 1, 0x43, 0x8B4B},  /* ...from a wall */
    inner_side = {TYPE_TANK_CORNER + 2, 0x4C, 0x8B87},
    inner_wall = {TYPE_TANK_CORNER + 3, 0x55, 0x8BC3};

static void show_corner(const Corner *c) {
    follow_camera();
    find_on_screen();
    attributes = (self.state & 1 ? 0x40 : 0) | (self.state & 2 ? 0x80 : 0);
    draw_shape(c->shape + self.timer);
}

static void begin_corner(const Corner *c, u8 way) {
    self.state = way;
    forget_shot();
    self.timer = 0;
    self.type = c->type;
    show_corner(c);
}

static void corner_speed(u8 x, u8 y) {
    self.speed_x = self.state & 1 ? -x : x;
    self.speed_y = self.state & 2 ? -y : y;
}

static void go_around(const Corner *c) {
    source = word(c->list);
    if (self.timer < 8) {
        corner_speed(rd(source + self.timer), rd(source + 8 + self.timer));
        self.timer++;
        move_y();
        move_x();
        show_corner(c);
        return;
    }
    self.direction = LEFT ? 0x80 : 0x0F;
    self.type = rd(source + 16 + self.state);
    corner_speed(rd(source + 20), rd(source + 21));
    show_corner(c);
    self.state = self.timer = 0;
}

OBJECT(f_6_8AF6) { show_corner(&outer_side); }
OBJECT(f_6_8AF9) { go_around(&outer_side); }
OBJECT(f_6_8B32) { show_corner(&outer_wall); }
OBJECT(f_6_8B35) { go_around(&outer_wall); }
OBJECT(f_6_8B6E) { show_corner(&inner_side); }
OBJECT(f_6_8B71) { go_around(&inner_side); }
OBJECT(f_6_8BAA) { show_corner(&inner_wall); }
OBJECT(f_6_8BAD) { go_around(&inner_wall); }
ALSO(f_6_8AEB, f_6_8B0A, f_6_8B0C, f_6_8B27, f_6_8B46, f_6_8B48, f_6_8B63, f_6_8B82, f_6_8B84, f_6_8B9F, f_6_8BBE, f_6_8BC0)
ALSO(f_6_8BDB, f_6_8C28, f_6_8C43)

/* ---- on the ground and in the air ---- */
enum { JUMP_SPEEDS = 0x94F1, SQUAT_TIME = 0x9637 };
#define PRESSED(button) (pressed_once[0] & (button))

static void squat(void) {
    self.state++;
    squats = rd(SQUAT_TIME);
}

/* -> it hovers upwards */
static int hover(void) {
    if (self.blink || !(equipment & HAS_HOVER) || under_water & 0x80 || !hover_fuel || !(held[0] & BUTTON_A)) {
        hovering = 1;
        return 0;
    }
    hovering = 2;
    if ((time & 7) == 3) play_sound(0x30);
    hover_fuel--;
    u8 speed = self.speed_y - 1;
    self.speed_y = speed & 0x80 && speed < 0xF0 ? 0xF0 : speed;
    return 1;
}

static void change_speed_y(void) {
    if (self.health) {
        if (hovering && hover()) return;
        if (self.speed_y >= 0xDC && !(held[0] & BUTTON_A)) {    /* a short jump */
            self.speed_y = 0;
            return;
        }
    }
    self.speed_y += 2;
    if (!(under_water & 0x80)) limit(&self.speed_y, 0x40);
    else if (!(self.speed_y & 0x80) && self.speed_y > 8) self.speed_y = 8;
}

/* moves to the side -> 1: it goes on as another type */
static int drive(void) {
    move_x();
    u8 x = self.x;
    if (!stop_x()) {            /* does the ground end here? */
        if ((self.y & 0xFF) != 0x80 || !(BLOCK(ROW) & SOLID) || (upgrades & CLIMBER) != CLIMBER) return 0;
        x = self.x;
        if (x >= 0xC0 && left_right == BUTTON_RIGHT && !(BLOCK(ROW + 1) & SOLID)) {
            set_x(0xC0);
            begin_corner(&outer_side, 0);
            return 1;
        }
        if (x < 0x40 && left_right == BUTTON_LEFT && !(BLOCK(ROW - 1) & SOLID)) {
            set_x(0x40);
            begin_corner(&outer_side, 1);
            return 1;
        }
        return 0;
    }
    self.speed_x = 0;
    if (self.state) return 0;
    x = self.x;
    int right = x == 0x40 && left_right == BUTTON_RIGHT;
    if (!right && !(x == 0xC0 && left_right == BUTTON_LEFT)) return 0;
    self.direction = right ? 0x0F : 0x80;
    if (is_door(BLOCK(right ? 1 : -1))) {
        hover_starts = 0;
        enter_door();
        return 1;
    }
    if (!(upgrades & UP_WALLS) || BLOCK(-ROW) & SOLID) return 0;
    begin_corner(&inner_side, right ? 0 : 1);
    return 1;
}

/* -> the player has left it */
static int land(void) {
    self.speed_y = 0;
    if (leave_tank()) return 1;
    if (hovering) {
        hover_starts = 6;
        hovering = 0;
    }
    self.state &= 3;
    if (self.state == STANDS) {
        if (PRESSED(BUTTON_A)) {
            play_sound(0x2E);
            squat();
        }
    } else if (self.state == IN_AIR) {
        play_sound(0x2D);
        squat();
    } else if (self.state == LANDS && PRESSED(BUTTON_A)) {
        self.state = JUMPS;
        squats = rd(SQUAT_TIME);
    } else if (!--squats && ++self.state == IN_AIR) {
        self.speed_y = rd(JUMP_SPEEDS + (under_water & 0x80 ? 1 : 0));
    }
    return 0;
}

static void in_air(void) {
    if (under_water & 0x80 && upgrades & CAN_DIVE) {
        self.type = TYPE_TANK_DIVES;
        return;
    }
    if (upgrades & CAN_HOVER && PRESSED(BUTTON_A) && !hovering) {
        hovering = 2;
        hover_starts = 6;
    }
    if (self.state != IN_AIR) {
        self.state = IN_AIR;
        self.speed_y = 0;
    }
}

OBJECT(f_6_92D2) { show_tank(); }
OBJECT(f_6_92D5) {
    set_reach(0xC0, 0x80);
    clear_block();
    check_water();
    slippery = on_ice();
    steer();
    change_speed_y();
    if (drive()) return;
    move_y();
    if (!stop_y()) in_air();
    else if (self.speed_y & 0x80) self.speed_y = 0;
    else if (land()) return;
    if (hover_starts) hover_starts--;
    if (!(self.state & 1)) squats = 0;
    shot_way = turn();
    fire();
    if (PRESSED(BUTTON_DOWN) && is_door_below(BLOCK(0))) leave_with(GO_THROUGH_DOOR);
    show_tank();
}
ALSO(f_6_8E28, f_6_94F3, f_6_9638, f_6_9699, f_6_96B9, f_6_96CC, f_6_894C)

/* ---- on walls and ceilings ---- */
/* turn_shots: the place where shots begin turns with the tank */
static void turn_shots(int quarters) {
    u8 way = turn();
    shot_way = way + quarters;
    for (; quarters; quarters--) {
        u8 x = shot_x;
        shot_x = -shot_y;
        shot_y = x;
    }
}

static void show_on_ceiling(void) {
    follow_camera();
    begin_picture(24, 16);
    u8 x = screen_x, y = screen_y;
    screen_y -= 4;
    attributes = 0x40;
    draw_wheels(&screen_x, (self.x & 0xFF) >> 6);
    screen_x = x;
    screen_y = y + wheels_in() - 3;
    if (self.speed_x && self.x & 0x40) screen_y++;
    if (turret) {
        draw_turret_up(AIMS_UP, 0xC0, 0x80);
    } else {
        attributes = 0xC0;
        draw_shape(BODY + body_turn());
    }
}

static void show_on_wall(int right) {
    follow_camera();
    begin_picture(16, 24);
    u8 x = screen_x, y = screen_y;
    screen_x += right ? 4 : -4;
    attributes = right ? 0x80 : 0;
    draw_wheels(&screen_y, (self.y & 0xFF) >> 6);
    screen_x = right ? x + 3 - wheels_in() : x + wheels_in() - 3;
    screen_y = y;
    if (self.speed_y && self.y & 0x40) screen_x--;
    if (turret) {
        if (right) draw_turret_up(AIMS_UP_ON_WALL, 0xC0, 0x40);
        else draw_turret_up(AIMS_UP_ON_WALL, 0, 0x80);
    } else {
        attributes = right ? 0xC0 : 0;
        draw_shape(BODY_ON_WALL + body_turn());
    }
}

/* below a ceiling -> 1: it goes on as another type */
static int drive_on_ceiling(void) {
    self.speed_x = -self.speed_x;
    steer();
    self.speed_x = -self.speed_x;
    move_x();
    if (stop_x()) {
        if (BLOCK(ROW) & SOLID) return 0;
        u8 x = self.x;
        if (left_right == BUTTON_RIGHT && x == 0xC0) begin_corner(&inner_side, 3);
        else if (left_right == BUTTON_LEFT && x == 0x40) begin_corner(&inner_side, 2);
        else return 0;
        return 1;
    }
    u8 x = self.x;
    if (x < 0x40 && left_right == BUTTON_RIGHT && !(BLOCK(-ROW - 1) & SOLID)) {
        set_x(0x40);
        begin_corner(&outer_side, 3);
        return 1;
    }
    if (x >= 0xC0 && left_right == BUTTON_LEFT && !(BLOCK(-ROW + 1) & SOLID)) {
        set_x(0xC0);
        begin_corner(&outer_side, 2);
        return 1;
    }
    return 0;
}

OBJECT(f_6_8E8E) { show_on_ceiling(); }
OBJECT(f_6_8E91) {
    clear_block();
    set_reach(0xC0, 0x80);
    check_water();
    set_y(0x80);
    if ((upgrades & CLIMBER) != CLIMBER) {
        falls_off();
        return;
    }
    if (drive_on_ceiling()) return;
    if (!(BLOCK(-ROW) & SOLID)) {
        falls_off();
    } else if (PRESSED(BUTTON_A)) {
        self.speed_y = 32;
        falls_off();
    } else {
        turn_shots(2);
        fire();
        show_on_ceiling();
    }
}
ALSO(f_6_8F5B, f_6_8F5E, f_6_8F60)

/* The wall is at its left or right side. -> 1: it goes on as another type */
static int drive_on_wall(int right) {
    self.speed_x = right ? -self.speed_y : self.speed_y;
    steer();
    self.speed_y = right ? -self.speed_x : self.speed_x;
    move_y();
    u8 down = right ? BUTTON_LEFT : BUTTON_RIGHT, up = right ? BUTTON_RIGHT : BUTTON_LEFT;
    if (stop_y()) {
        if (BLOCK(right ? -1 : 1) & SOLID) return 0;
        if (left_right != (self.speed_y & 0x80 ? up : down)) return 0;
        begin_corner(&inner_wall, (self.speed_y & 0x80 ? 0 : 2) + right);
        return 1;
    }
    u8 y = self.y;
    if (y < 0x40 && left_right == up && !(BLOCK(right ? -ROW + 1 : -ROW - 1) & SOLID)) {
        set_y(0x40);
        begin_corner(&outer_wall, right ? 0 : 1);
        return 1;
    }
    if (y >= 0xC0 && left_right == down && !(BLOCK(right ? ROW + 1 : ROW - 1) & SOLID)) {
        set_y(0xC0);
        begin_corner(&outer_wall, right ? 2 : 3);
        return 1;
    }
    return 0;
}

static void on_wall(int right) {
    set_reach(0x80, 0xC0);
    if (right) clear_block();
    check_water();
    if (!right) clear_block();
    set_x(0x80);
    if (drive_on_wall(right)) return;
    int wall = right ? 1 : -1;
    if ((PRESSED(BUTTON_A) && !(BLOCK(-wall) & SOLID)) || !(BLOCK(wall) & SOLID)) {
        set_x(right ? 0x40 : 0xC0);
        self.speed_x = 0;
        falls_off();
        return;
    }
    turn_shots(right ? 3 : 1);
    fire();
    show_on_wall(right);
}

OBJECT(f_6_9000) { show_on_wall(0); }
OBJECT(f_6_9003) { on_wall(0); }
OBJECT(f_6_9165) { show_on_wall(1); }
OBJECT(f_6_9168) { on_wall(1); }
ALSO(f_6_90C0, f_6_90C3, f_6_90C5, f_6_922B, f_6_922E, f_6_9230)

/* ---- under water ---- */
enum { PROPELLER = 0x38 };

static void show_diving(void) {
    object_width = 24;
    object_height = 16;
    follow_camera();
    find_on_screen();
    hurt();
    u8 x = screen_x, y = screen_y;
    screen_y += 4;
    attributes = LEFT ? 0 : 0x40;
    draw_shape(PROPELLER + (left_right && time & (held[0] & BUTTON_A ? 2 : 4)));
    screen_x = x;
    screen_y = y + 4;
    attributes = 0;
    draw_shape(BODY + body_turn());
}

static void dive_to_side(void) {
    if (left_right == BUTTON_RIGHT) self.speed_x += 2;
    else if (left_right == BUTTON_LEFT) self.speed_x -= 2;
    else if (frame_count & 3 || !self.speed_x) return;
    else self.speed_x += self.speed_x & 0x80 ? 1 : -1;
    limit(&self.speed_x, held[0] & BUTTON_A ? 32 : 16);
}

static void dive_up_and_down(void) {
    if (held[0] & (BUTTON_UP | BUTTON_DOWN)) {
        self.speed_y += held[0] & BUTTON_UP ? -2 : 2;
        if (self.health) limit(&self.speed_y, 24);
        else self.speed_y = 48;
    } else {                    /* it sinks slowly */
        self.speed_y++;
        if (!(self.speed_y & 0x80) && self.speed_y > 4) self.speed_y = 4;
    }
}

OBJECT(f_6_8CA6) { show_diving(); }
OBJECT(f_6_8CA9) {
    set_reach(0xC0, 0x80);
    clear_block();
    if (!check_water()) {
        self.type = TYPE_TANK;
        show_diving();
        return;
    }
    self.state = 0;
    read_direction();
    dive_to_side();
    dive_up_and_down();
    move_y();
    if (stop_y()) {
        if (self.speed_y & 0x80) self.speed_y = 16;
        else self.type = TYPE_TANK;
    } else if (!(BLOCK(0) & WATER)) {   /* not above the surface */
        self.y = (self.y & 0xFF00) + 0x100;
        self.block += ROW;
        self.speed_y = 16;
    }
    move_x();
    if (stop_x() && !(self.y & 0xFF) && !(BLOCK(self.speed_x & 0x80 ? -ROW - 1 : -ROW + 1) & (SOLID | WATER))) {
        set_x(0x80);            /* on to the bank */
        self.y = ((self.y & 0xFF00) | 0x80) - 0x100;
        self.block -= ROW;
        self.state = 0;
    }
    turret = 0;
    u8 way = pressed_once[0] & (BUTTON_LEFT | BUTTON_RIGHT);
    int left = way == BUTTON_LEFT || (way != BUTTON_RIGHT && LEFT);
    shot_way = left ? 3 : 1;
    self.direction = left ? 0x80 : 0x0F;
    shot_x = left ? 0x90 : 0x70;
    shot_y = 0xC0;
    fire();
    show_diving();
}
ALSO(f_6_8DB6, f_6_8DCB)

/* ---- its end ---- */
enum { EXPLOSION = 0x8CA1 };

static void show_exploding(void) {
    visible(24, 16);
    attributes = 0;
    u8 i = self.timer >> 1;
    if (i < 5 && !(rd(EXPLOSION + i) & 0x80)) draw_shape(rd(EXPLOSION + i));
}

OBJECT(f_6_8C5A) { show_exploding(); }
OBJECT(f_6_8C5D) {
    set_reach(0xC0, 0x80);
    if (!self.timer) {
        chr_sprites = 6;
        play_sound(0x4A);
    }
    if (++self.timer == 0x50) {
        self.timer--;
        leave_with(GO_ON_AFTER_DEATH);
    }
    show_exploding();
}
ALSO(f_6_8C81, f_6_8C83)

/* ---- through a door, as in pilot.c ---- */
enum { DOOR_SHAPE = 0x31, DOOR_WAY = 0x980, DOOR_BLOCKS = 9, DOOR_TIME = 37 };

static void show_in_door(int door, int driven) {
    visible(24, 16);
    u8 x = screen_x, y = screen_y, blink = self.blink;
    self.blink = 0;
    screen_x += door;
    attributes = 0;
    draw_shape(DOOR_SHAPE);
    self.blink = blink;
    screen_x = x + driven;
    screen_y = y;
    draw_tank();
}

static void show_at_left(void) { show_in_door(-0x30, -self.timer); }
static void show_at_right(void) { show_in_door(0x20, self.timer); }

static void next_screen(void) {
    if (!glide()) self.type++;
    scroll_to_camera();
}

static int drive_in(int way) {
    if (++self.timer != DOOR_TIME) return 0;
    self.x += way * DOOR_WAY;
    self.block += way * DOOR_BLOCKS;
    self.type++;
    next_screen();
    return 1;
}

static void drive_out(void) {
    if (--self.timer) return;
    self.type = TYPE_TANK;
    save_checkpoint();
}

OBJECT(f_6_89E3) { forget_shot(); show_at_right(); }
OBJECT(f_6_89E6) { if (!drive_in(1)) { forget_shot(); show_at_right(); } }
OBJECT(f_6_8A0D) {}
OBJECT(f_6_8A10) { next_screen(); }
OBJECT(f_6_8A1B) { show_at_left(); }
OBJECT(f_6_8A1E) { drive_out(); show_at_left(); }
OBJECT(f_6_8A2C) { forget_shot(); show_at_left(); }
OBJECT(f_6_8A2F) { if (!drive_in(-1)) { forget_shot(); show_at_left(); } }
OBJECT(f_6_8A56) {}
OBJECT(f_6_8A59) { next_screen(); }
OBJECT(f_6_8A64) { show_at_right(); }
OBJECT(f_6_8A67) { drive_out(); show_at_right(); }
ALSO(f_6_8A07, f_6_8A29, f_6_8A50, f_6_8A72, f_6_8A75, f_6_8AB0)
