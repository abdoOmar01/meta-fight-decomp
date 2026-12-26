/* The player on foot, seen from the side; and what lies behind doors for both. */
#include "game.h"
#include "funcs.h"

/* self.state */
enum { STANDS, IN_AIR, CROUCHES, CLIMBS, SWIMS };
#define up_down (held[0] & (BUTTON_UP | BUTTON_DOWN))
#define left_right (held[0] & (BUTTON_LEFT | BUTTON_RIGHT))
#define BLOCK(distance) blocks[(u8)(self.block + (distance))]
#define SOLID 0x80
#define WATER 0x40

/* ---- outside the picture ---- */
/* An enemy waits until its place comes into the picture. Far away it goes back to the area's list. */
#define FAR_AWAY(a, b) (((((a) >> 8) - ((b) >> 8) + 8) & 0x7F) >= 0x20)

OBJECT(f_6_8124) {}
void wait_for_picture(void) {
    if (visible(32, 32)) {
        self.type = waiting_type[object_slot];
        return;
    }
    fC = FAR_AWAY(self.x, camera_x);
    hook_keep_waiting();
    if (fC || FAR_AWAY(self.y, camera_y)) let_go();
}

OBJECT(f_6_8127) { wait_for_picture(); }
ALSO(f_6_815B)

/* ---- the picture ---- */
enum { SHAPE_STANDS = 0x60, SHAPE_WALKS = 0x61, SHAPE_CROUCHES = 0x65, SHAPE_CLIMBS = 0x67, SWIMMING = 0x853E };

/* left: the picture is turned around */
static u8 facing(void) { return self.direction & 0x80 ? 0 : 0x40; }

/* the tank, where it was left */
static void draw_parked_tank(void) {
    if (boarding) boarding--;
    if (player_kind || area != parked_area) return;
    Object own = self;
    self.x = parked_x;
    self.y = parked_y;
    self.direction = parked_direction;
    self.blink = 0;
    if (visible(24, 16)) draw_tank();
    self.x = own.x;
    self.y = own.y;
    self.direction = own.direction;
    self.blink = own.blink;
}

static void draw_pilot(void) {
    attributes = facing();
    u8 shape;
    switch (self.state) {
    case STANDS:
        if (!self.speed_x || (slippery && !left_right)) shape = SHAPE_STANDS;
        else shape = SHAPE_WALKS + (((screen_x >> 2) + ((camera_x & 0xFF) >> 6)) & 3);
        break;
    case IN_AIR: shape = SHAPE_WALKS; break;
    case CROUCHES: shape = SHAPE_CROUCHES + (self.x >> 6 & 1); break;
    case CLIMBS:
        attributes = self.y & 0x80 ? 0x40 : 0;
        shape = SHAPE_CLIMBS;
        break;
    default:
        source = word(SWIMMING);
        draw_shape_of((time & (held[0] & 15 ? 8 : 32)) != 0);
        draw_parked_tank();
        return;
    }
    draw_shape(shape);
    draw_parked_tank();
}

/* ---- damage ---- */
static void hurt(void) {
    if (self.blink || !self.health) {
        forget_shot();
        return;
    }
    u8 power = place_shot(0x7F);
    if (!(power & 0x80)) {
        if (!in_water(BLOCK(0))) return;
        power = 0x40;
    }
    power &= 0x7F;
    if (!power) return;
    slow_down();
    power *= 2;
    self.health = self.health >= power ? self.health - power : 0;
    self.state = IN_AIR;
    self.blink = 32;
    play_sound(0x33);
}

static void show_pilot(void) {
    object_width = 8;
    object_height = 16;
    follow_camera();
    find_on_screen();
    hurt();
    if (!self.health && !self.blink) {
        self.type = TYPE_PILOT_DIES;
        self.timer = 0;
        game_mode |= MODE_DYING;
    }
    draw_pilot();
}

/* ---- what the buttons do ---- */
static void throw(void) {
    if (!(pressed_once[0] & BUTTON_B)) return;
    int at = free_slot(1, 2);
    if (at < 0) return;
    objects[at] = TYPE_PILOT_SHOT;
    copy_to(at);
    play_sound(0x34);
}

/* the tank stands here */
static void enter_tank(void) {
    if (!(pressed_once[0] & BUTTON_SELECT) || parked_area != area) return;
    if ((u16)(parked_x - (self.x - 0x80)) >> 8 & 0x7F) return;
    if (((parked_y >> 8) - (self.y >> 8)) & 0x7F) return;
    self.type = TYPE_PILOT_BOARDS;
    self.x = parked_x;
    boarding = 22;
    self.speed_y = -28;
    play_sound(0x3E);
}

static u8 aligned(u16 at) { return ((at & 0xFF) + 0x20) & 0xC0; }

void align_camera(void) {
    camera_x = (camera_x & 0xFF00) | aligned(camera_x);
    camera_y = (camera_y & 0xFF00) | aligned(camera_y);
}

static void enter_door(void) {
    align_camera();
    self.timer = self.blink = slippery = 0;
    self.type = self.direction & 0x80 ? TYPE_PILOT_DOOR_LEFT : TYPE_PILOT_DOOR_RIGHT;
}

/* ---- moving ---- */
static void accelerate(int by) { self.speed_x += self.direction & 0x80 ? -by : by; }

static void stand_on(u8 state) {
    set_y(0x80);
    self.state = state;
}

/* -> it goes through a door */
static int walk(void) {
    if (self.state == STANDS && !(self.direction & 0x40)) {
        slippery = on_ice();
        if (!slippery) accelerate(2);
        else if (!(time & 3)) accelerate(1);
    } else if (self.state == STANDS) {
        if (!slippery && self.speed_x) self.speed_x += self.speed_x & 0x80 ? 1 : -1;
    } else if (!(self.direction & 0x40)) {
        accelerate(1);
    }
    if (self.state == STANDS && pressed_once[0] & BUTTON_A) {
        self.speed_y = rd(0x855C);
        self.state = IN_AIR;
        play_sound(0x3B);
    }
    limit(&self.speed_x, BLOCK(0) & WATER ? 8 : 16);
    move_x();
    if (stop_x()) {
        if (self.state == STANDS && !(self.direction & 0x40) && is_door(BLOCK(self.speed_x & 0x80 ? -1 : 1))) {
            enter_door();
            return 1;
        }
        self.speed_x = 0;
    }
    return 0;
}

static void crawl(void) {
    set_reach(0x80, 0x40);
    if (pressed_once[0] & BUTTON_UP) stand_on(STANDS);
    self.speed_x = self.direction & 0x40 ? 0 : self.direction & 0x80 ? -4 : 4;
    move_x();
    stop_x();
}

/* it stands on something: what now? */
static void on_ground(void) {
    if (pressed_once[0] & BUTTON_DOWN) {
        if (is_door(BLOCK(0))) {
            leave_with(GO_THROUGH_DOOR);
        } else if (is_ladder(BLOCK(ROW))) {
            self.state = CLIMBS;
            return;
        } else {
            self.state = CROUCHES;
            set_y(0xC0);
            return;
        }
    } else if (pressed_once[0] & BUTTON_UP) {
        if (is_ladder(BLOCK(-ROW))) {
            self.state = CLIMBS;
        } else if (BLOCK(0) & WATER) {
            self.speed_y = -16;
            self.state = SWIMS;
        }
        return;
    }
    enter_tank();
}

enum { HURTS = 0x32, KILLS = 0x40 };    /* speed at the end of a fall */

static void come_down(void) {
    self.speed_y += 2;
    limit(&self.speed_y, 0x40);
    move_y();
    if (!stop_y()) {
        self.state = BLOCK(0) & WATER ? SWIMS : IN_AIR;
        if (pressed_once[0] & BUTTON_A && is_ladder(BLOCK(0))) self.state = CLIMBS;
        return;
    }
    if (self.speed_y & 0x80) {
        self.speed_y = 0;
        return;
    }
    if (self.state == IN_AIR) self.state = STANDS;
    if (self.speed_y < HURTS) {
        self.speed_y = 0;
    } else {
        self.state = IN_AIR;
        self.blink = 8;
        self.health = self.speed_y < KILLS && self.health >= 0x40 ? self.health - 0x40 : 0;
        self.speed_y = -32;
        if (!self.health) return;
    }
    on_ground();
}

static void climb(void) {
    set_x(0x80);
    self.speed_x = 0;
    if (!is_ladder(BLOCK(0))) {
        self.state = IN_AIR;
    } else {
        self.speed_y = !up_down ? 0 : up_down == BUTTON_DOWN ? 8 : -8;
        move_y();
        /* the end of the ladder, below or above */
        int down = !(self.speed_y & 0x80), low = self.y & 0xFF;
        if (self.speed_y && low >= 0x80 && (down || low < 0x90) && BLOCK(ROW) & SOLID && is_ladder(BLOCK(ROW)) != down) stand_on(STANDS);
    }
    if (pressed_once[0] & BUTTON_A) {
        self.state = IN_AIR;
        self.speed_y = -32;
    }
}

static void swim(void) {
    set_reach(0x40, 0x40);
    if (!(self.direction & 0x40)) accelerate(1);
    else if (!(time & 1) && self.speed_x) self.speed_x += self.speed_x & 0x80 ? 1 : -1;
    limit(&self.speed_x, 16);
    move_x();
    if (stop_x() && (self.y & 0xFF) < 0x41) {           /* out of the water, on to the bank */
        int left = self.speed_x & 0x80;
        if (!(BLOCK(left ? -ROW - 1 : -ROW + 1) & (SOLID | WATER))) {
            stand_on(STANDS);
            self.y -= 0x100;
            self.block -= ROW;
            set_x(left ? 0x20 : 0xE0);
        }
    }
    if (up_down == BUTTON_DOWN) self.speed_y++;
    else if (up_down == BUTTON_UP) self.speed_y--;
    else if (self.speed_y != 16) self.speed_y += (u8)(self.speed_y - 16) & 0x80 ? 1 : -1;
    if (self.speed_y & 0x80) {
        if (self.speed_y < 0xF0) self.speed_y = 0xF0;
    } else if (self.speed_y > 0x20) {
        self.speed_y = 0x20;
    }
    move_y();
    if (stop_y()) {
        if (self.speed_y & 0x80) self.speed_y = 16;
        else stand_on(STANDS);
    } else if ((self.y & 0xFF) < 0x40 && !(BLOCK(-ROW) & WATER)) {
        set_y(0x40);
        self.speed_y = 8;
    }
    if (pressed_once[0] & BUTTON_A && is_ladder(BLOCK(0))) self.state = CLIMBS;
}

OBJECT(f_6_815C) { show_pilot(); }
OBJECT(f_6_815F) {
    set_reach(0x40, 0x80);
    if (self.health) {
        if (left_right == BUTTON_RIGHT) self.direction = 0;
        else if (left_right == BUTTON_LEFT) self.direction = 0x80;
        else self.direction |= 0x40;
    } else if (self.state == IN_AIR) {
        self.blink = 4;
    } else {
        show_pilot();
        return;
    }
    switch (self.state) {
    case STANDS:
    case IN_AIR:
        if (!walk()) {
            come_down();
            throw();
        }
        break;
    case CROUCHES:
        crawl();
        come_down();
        throw();
        break;
    case CLIMBS: climb(); break;
    case SWIMS:
        swim();
        throw();
        break;
    }
    show_pilot();
}
ALSO(f_6_848F, f_6_8491, f_6_84B6, f_6_85E0, f_6_8622, f_6_86EC, f_6_8809, f_6_88E7)

/* ---- it dies ---- */
enum { DEATH_FRAMES = 0x85C8, DEATH_TILES = 0x85BC, DEATH_TURNS = 0x85C2 };

static void show_dying(void) {
    visible(16, 16);
    u8 i = self.timer >> 2, frame = rd(DEATH_FRAMES + (i < 0x18 ? i : 0x17));
    tile = rd(DEATH_TILES + frame);
    attributes = rd(DEATH_TURNS + frame);
    draw_group(SQUARE);
    sprites_to_list();
    draw_parked_tank();
}

OBJECT(f_6_855D) { show_dying(); }
OBJECT(f_6_8560) {
    set_reach(0x80, 0x80);
    if (!self.timer) {
        clear_objects();
        chr_sprites = 6;
        game_mode |= MODE_DYING;
        play_sound(0x51);
    }
    if (self.timer != 0xFF) self.timer++;
    if (self.timer == 0x90) leave_with(GO_ON_AFTER_DEATH);
    show_dying();
}
ALSO(f_6_858F, f_6_8591)

/* ---- into the tank ---- */
static void show_boarding(void) {
    visible(8, 16);
    follow_camera();
    forget_shot();
    attributes = facing();
    draw_shape(SHAPE_WALKS);
    draw_parked_tank();
}

OBJECT(f_6_8675) { show_boarding(); }
OBJECT(f_6_8678) {
    set_reach(0x40, 0x80);
    self.speed_y += 2;
    move_y();
    stop_y();
    if (boarding) {
        show_boarding();
        return;
    }
    self.type = TYPE_TANK;
    self.health = tank_health;
    self.speed_x = self.speed_y = 0;
    self.x = parked_x;
    self.y = parked_y;
    self.direction = parked_direction;
    self.block = block_index();
    visible(24, 16);
    draw_tank();
    player_kind = 0xFF;
}
ALSO(f_6_86CA)

/* ---- through a door to the next screen ---- */
/* First it walks into the door, then the picture moves on, then it comes out. */
enum { DOOR_SHAPE = 0x31, DOOR_WAY = 0x880, DOOR_BLOCKS = 9, DOOR_TIME = 28 };

static void show_in_door(int door, int walked) {
    visible(8, 16);
    u8 x = screen_x, y = screen_y;
    screen_x += door;
    attributes = 0;
    draw_shape(DOOR_SHAPE);
    screen_x = x + walked;
    screen_y = y;
    draw_pilot();
}

static void show_at_left(void) { show_in_door(-0x28, -self.timer); }
static void show_at_right(void) { show_in_door(0x18, self.timer); }

static void next_screen(void) {
    if (!glide()) self.type++;
    scroll_to_camera();
    draw_parked_tank();
}

/* -> it has disappeared */
static int walk_in(int way) {
    if (++self.timer != DOOR_TIME) return 0;
    self.x += way * DOOR_WAY;
    self.block += way * DOOR_BLOCKS;
    self.type++;
    next_screen();
    return 1;
}

static void walk_out(void) {
    if (--self.timer) return;
    self.type = TYPE_PILOT;
    save_checkpoint();
}

OBJECT(f_6_8711) { forget_shot(); show_at_right(); }
OBJECT(f_6_8714) { if (!walk_in(1)) { forget_shot(); show_at_right(); } }
OBJECT(f_6_873B) { draw_parked_tank(); }
OBJECT(f_6_873E) { next_screen(); }
OBJECT(f_6_874B) { show_at_left(); }
OBJECT(f_6_874E) { walk_out(); show_at_left(); }
OBJECT(f_6_875C) { forget_shot(); show_at_left(); }
OBJECT(f_6_875F) { if (!walk_in(-1)) { forget_shot(); show_at_left(); } }
OBJECT(f_6_8786) { draw_parked_tank(); }
OBJECT(f_6_8789) { next_screen(); }
OBJECT(f_6_8796) { show_at_right(); }
OBJECT(f_6_8799) { walk_out(); show_at_right(); }
ALSO(f_6_8735, f_6_8748, f_6_8759, f_6_8780, f_6_8793, f_6_87A4, f_6_87A7, f_6_87D8)

/* ---- its shots ---- */
static void begin_pilot_shot(void) {
    self.speed_x = self.direction & 0x80 ? -48 : 48;
    self.speed_y = 0;
    self.y += 0x20;
    self.block = block_index();
    self.timer = 32;
    self.type++;
}

OBJECT(f_6_8828) { begin_pilot_shot(); }
OBJECT(f_6_882B) { begin_pilot_shot(); }

static void end_pilot_shot(void) {
    small_explosion();
    remove_shot();
}

static void show_pilot_shot(void) {
    if (!visible(16, 16)) {
        remove_shot();
    } else if (place_shot(1) & 0x80) {
        end_pilot_shot();
    } else {
        attributes = 0;
        tile = 0x25;
        draw_sprite();
    }
}

OBJECT(f_6_884E) { show_pilot_shot(); }
OBJECT(f_6_8851) {
    set_reach(0x80, 0x80);
    move_x();
    if (BLOCK(0) & SOLID || !--self.timer) end_pilot_shot();
    else show_pilot_shot();
}
ALSO(f_6_8865, f_6_8884, f_6_8887)

/* ---- out of the tank ---- */
/* -> the player has left it */
int leave_tank(void) {
    if (!(pressed_once[0] & BUTTON_SELECT)) return 0;
    clear_shots();
    tank_health = self.health;
    self.health = 0xFF;
    player_kind = turret = 0;
    parked_area = area;
    parked_direction = self.direction;
    parked_x = self.x;
    parked_y = self.y;
    boarding = 30;
    self.state = STANDS;
    play_sound(0x3E);
    self.type = TYPE_PILOT;
    self.speed_y = -16;
    if (!(BLOCK(-ROW) & SOLID)) set_y(0);
    draw_parked_tank();
    return 1;
}
ALSO(f_6_888A)
