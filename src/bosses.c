/* The bosses.
 *
 * The large ones are pictures of the background, which moves with them; only what they
 * throw, and some of their parts, are sprites. While one dies, boss_dies counts upwards;
 * at the start it counts down from 255, and the boss only appears. */
#include "game.h"
#include "funcs.h"

#define work boss_work                  /* each boss uses it in its own way */
#define MASK_OF_AREA 0xB62B
enum { TYPE_REST = 0x5A, TYPE_LAST_BOSS = 0x68, TYPE_REWARD = 0x6A };
enum { HURT_FRAMES = 6 };               /* so long it stands still after a hit */

static u8 halved(u8 n, int times) { return (s8)n >> times; }

static void size(u8 width, u8 height) {
    object_width = width;
    object_height = height;
}

static void move_both(void) {
    move_y();
    move_x();
}

static void clear_work(void) { memset(work, 0, 128); }

/* one block below */
static void throw(u8 type) {
    u16 y = self.y;
    self.y = (y & 0xFF) | (u8)((y >> 8) + 1) << 8;
    add_object(type);
    self.y = y;
}

/* half as fast as a shot that is aimed */
static void aim_slowly(void) {
    aim_in_blocks();
    self.speed_x = halved(self.speed_x, 1);
    self.speed_y = halved(self.speed_y, 1);
}

/* as far as it stays in the picture */
static int shift(u8 *at, u8 by) {
    int to = *at + (s8)by;
    *at = to;
    return to >= 0 && to < 256;
}

static int shift_x(u8 by) { u8 x = screen_x; int in = shift(&x, by); screen_x = x; return in; }
static int shift_y(u8 by) { u8 y = screen_y; int in = shift(&y, by); screen_y = y; return in; }

static int soft_part(u8 mark) { int hit = hit_by_shot(mark); if (hit) play_sound(0x0C); return hit; }
static int hard_part(u8 mark) { int hit = touches_shot(mark); if (hit) play_sound(0x0D); return hit; }

/* ---- the picture ---- */
enum { BOSS_COLOURS = 0x95C9 };

static void set_colour(u8 i, u8 colour) { palette[i] = full_palette[i] = colour; }

static void set_colours(u8 first, u16 from, int count) { while (count--) set_colour(first + count, rd(from + count)); }

/* the more, the longer it dies */
static void darken_boss(void) {
    static const u8 first[5] = {0, 4, 8, 12, 24};
    tile = boss_dies >> 2;
    for (int i = 0; i < 5; i++) darken_three(first[i]);
}

/* One of eight quarters of the two name tables comes to where the object is. */
static void show_picture(u8 number) {
    tile = number;
    black_background();
    u8 at = (number & 3) * 4;
    if (!self.blink) {
        for (int i = 0; i < 4; i++) set_colour(at + i, rd(BOSS_COLOURS + (area & 7) * 4 + i));
        if (boss_dies) {
            darken_boss();
            tile = number;
        }
    } else {
        for (int i = 0; i < 4; i++) palette[at + i] = palette[16 + (time & 3) * 4 + i];
    }
    int x = (number & 3) * 64 + 28 - screen_x;
    scroll_page = scroll_page << 1 | (number >> 2 & 1);
    if (x < 0) scroll_page++;
    scroll_x = x;
    scroll_y = 0xBF - screen_y;
}

/* the picture stands still */
static void fix_picture(void) {
    scroll_y = 8;
    name_camera_y = 1;
}
ALSO(f_3_955B, f_3_95E9)

/* ---- the end of a boss ---- */
static u8 boss_mask(void) { return rd(MASK_OF_AREA + (area & 7)); }

/* what it does in this frame */
enum { FIGHTS, DIES, GONE };
static int boss_state(void) {
    if (self.health) {
        if (!boss_dies) return FIGHTS;
        if (--boss_dies) return DIES;
        play_sound(rd(0x97C5 + (area & 7)));    /* here it is */
        return FIGHTS;
    }
    if (!(time & 1)) {
        if (!boss_dies) {
            play_sound(0x0A);
            play_sound(0x0B);
        }
        if (++boss_dies >= 0x80) {
            black_background();
            bosses_beaten |= boss_mask();
            self.type = TYPE_REST;
            leave_with(0);
            return GONE;
        }
    }
    if (boss_dies < 0x60) {
        u16 x = self.x, y = self.y;
        set_x(next_random());
        set_y(next_random());
        self.x += ((next_random() & 7) - 4) * 0x100;
        self.y += ((next_random() & 7) - 4) * 0x100;
        add_object(0x14);
        self.x = x;
        self.y = y;
    }
    return boss_dies ? DIES : FIGHTS;
}
ALSO(f_3_971A, f_3_9723, f_3_97B9, f_3_97CD)

/* ---- 5A, 5B, 6A: the place where it waits, and what it leaves ---- */
OBJECT(f_3_960A) {}
OBJECT(f_3_960D) {
    if (player.type != TYPE_PLAYER) return;
    if (!visible(16, 16)) {
        wait_outside();
    } else if (!(bosses_beaten & boss_mask())) {
        self.timer = 0xC0;
        play_sound(0x08);
        clear_work();
        self.type++;
    } else if (equipment & boss_mask()) {
        remove_enemy();
    } else if (area == 7) {
        boss_dies = 0xFF;
        leave_with(GO_TO_BOSS);
        self.type = TYPE_LAST_BOSS;
    } else {
        self.type = TYPE_REWARD;
    }
}

/* the colours flash as a warning */
static void show_warning(void) {
    if (player.type == TYPE_PLAYER) {
        flash_background();
        return;
    }
    restore_background();
    play_area_music();
    let_go();
}

OBJECT(f_3_965F) { show_warning(); }
OBJECT(f_3_9662) {
    if (--self.timer) {
        show_warning();
        return;
    }
    self.type = rd(0x968E + (area & 7));
    boss_dies = 0xFF;
    leave_with(GO_TO_BOSS);
}

static void run_reward(void) {
    if (!visible(16, 16)) {
        wait_outside();
        return;
    }
    if (brightness_step & TAKES_REWARD) {       /* everything stands still until the music ends */
        if (!sound_cue) return;
        brightness_step &= 0xFF ^ TAKES_REWARD;
        play_area_music();
        equipment |= boss_mask();
        upgrades |= rd(0x96F8 + (area & 7));
        leave_with(GO_TO_BOSS_PLACE);
        return;
    }
    if (equipment & boss_mask()) {
        remove_enemy();
        return;
    }
    if (touches_player(0)) {
        sound_cue = 0;
        play_sound(0x3A);
        brightness_step |= TAKES_REWARD;
    }
    tile = rd(0x9712 + (area & 7));
    attributes = 1;
    draw_group(WIDE_3);
}

OBJECT(f_3_9696) { run_reward(); }
OBJECT(f_3_9699) { run_reward(); }
ALSO(f_3_967B)

/* ---- 5C/5D: jumps around and spits ---- */
#define height work[0]                  /* above the ground */
#define rising work[1]
#define script_at work[2]
enum { STANDS, JUMPS, SPITS, SPITS_THREE, LONG_TONGUE, SHORT_TONGUE };
enum { SCRIPT_AREA_3 = 0x8FED, SCRIPT_ELSEWHERE = 0x8FFF };     /* self.state, one after another */

static void begin_jumper(void) {
    height = rising = 0;
    script_at = 0xFF;
    self.timer = 1;
    self.health = 0x60;
    self.type++;
}

OBJECT(f_3_8D99) { begin_jumper(); }
OBJECT(f_3_8D9C) { begin_jumper(); }

static void boss_jumps(void) {
    if (!self.timer) {
        play_sound(0x12);
        rising = 0x18;
        self.timer = 2;
        u16 x = self.x, y = self.y;     /* not quite to the pilot */
        self.y += (next_random() & 7) * 0x100;
        u8 aside = next_random() & 3;
        self.x += (random & 0x80 ? -aside : aside) * 0x100;
        aim_in_blocks();
        self.speed_x = halved(self.speed_x, 3);
        self.speed_y = halved(self.speed_y, 3);
        self.x = (self.x & 0xFF) | (x & 0xFF00);
        self.y = (self.y & 0xFF) | (y & 0xFF00);
    }
    height += halved(rising, 1);
    if (!height) {
        self.timer = 8;
        self.state = STANDS;
        return;
    }
    self.timer++;
    rising--;
    move_y();
    stop_large_y(2, 8);
    move_x();
    stop_large_x(2, 8);
}

/* the timer has reached this place */
static int is_time(u8 all, u8 at) {
    if (!self.timer) self.timer = all;
    return self.timer == at;
}

static void run_jumper(void) {
    set_reach(0x80, 0xC0);
    if (boss_state() != FIGHTS || self.blink >= HURT_FRAMES) return;
    if (!--self.timer) {
        source = word(area == 3 ? SCRIPT_AREA_3 : SCRIPT_ELSEWHERE);
        script_at++;
        while (rd(source + script_at) & 0x80) script_at = 0;
        self.state = rd(source + script_at);
    }
    switch (self.state) {
    case JUMPS:
        boss_jumps();
        break;
    case SPITS:
        if (!is_time(30, 10)) break;
        play_sound(0x15);
        throw(0x71);
        self.timer = 8;
        self.state = STANDS;
        break;
    case SPITS_THREE:
        if (!is_time(30, 5)) break;
        play_sound(0x15);
        for (int i = 0; i < 3; i++) throw(0x6B);
        break;
    case LONG_TONGUE:
        if (!is_time(60, 50)) break;
        play_sound(0x16);
        throw(0x6F);
        break;
    case SHORT_TONGUE:
        if (!is_time(64, 48)) break;
        play_sound(0x16);
        throw(0x6D);
        break;
    default:
        if (!self.timer) self.timer = 32;
    }
}

static void show_jumper(void) {
    size(16, 16);
    if (darkness) return;
    find_on_screen();
    u8 x = screen_x, y = screen_y, picture = 4;         /* nothing */
    screen_y = y - height;
    if (y >= height && screen_y >= 16) {
        screen_y -= 16;
        if (self.state == STANDS) picture = 0;
        else if (self.state == JUMPS) picture = 2;
        else if (self.state <= SHORT_TONGUE) picture = 1;       /* its mouth is open */
    }
    show_picture(picture);
    screen_x = x;
    screen_y = y;
    if (boss_dies || height) return;
    if (picture == 1 && !self.blink) {
        size(16, 16);
        screen_y += 16;
        int hit = hit_by_shot(0x20);
        screen_y -= 16;
        if (hit) {
            play_sound(0x14);
            return;
        }
    }
    size(48, 32);
    if (touches_shot(0x30)) play_sound(0x10);
}

OBJECT(f_3_8DB4) { show_jumper(); }
OBJECT(f_3_8DB7) {
    run_jumper();
    if (self.type != TYPE_REST) show_jumper();
}
ALSO(f_3_8F41)

/* 6B/6C: what it spits hops over the ground */
static void begin_spit(void) {
    self.speed_x = (next_random() & 15) - 8;
    self.speed_y = (next_random() & 3) + 24;
    self.timer = 0;                     /* height */
    self.state = 10;                    /* upwards */
    self.type++;
}

static void show_spit(void) {
    if (!visible(16, 16)) {
        remove_object();
        return;
    }
    touches_shot(0x20);
    screen_y -= self.timer;
    attributes = 2;
    tile = 0x7D;
    draw_sprite();
}

OBJECT(f_3_9033) { begin_spit(); }
OBJECT(f_3_9036) { begin_spit(); }
OBJECT(f_3_9055) { show_spit(); }
OBJECT(f_3_9058) {
    set_reach(0x80, 0x80);
    move_both();
    self.state--;
    self.timer += self.state;
    if (!self.timer) self.state = 8;
    show_spit();
}

/* 6D-70: its tongue comes out and goes back; self.timer = parts */
static void begin_tongue(void) {
    self.type++;
    self.timer = 0;
    self.state = 1;
}

/* -> it is still there */
static int move_tongue(u8 longest) {
    if (!(self.state & 0x80) && self.timer == longest) self.state = -1;
    self.timer += self.state;
    if (!(self.timer & 0x80)) return 1;
    remove_object();
    return 0;
}

/* one row further down -> it is in the picture */
static int next_row(void) {
    screen_y += 16;
    return screen_y < 0xF0;
}

static u8 tongue_parts(void) { return self.timer < 5 ? self.timer : 5; }

static void draw_wide(u8 number) {
    tile = number;
    draw_group(WIDE_2);
}

static u8 flipping(void) { return (time & 2 ? 0x40 : 0) | 2; }

static void show_short_tongue(void) {
    visible(16, 16);
    screen_y += 4;
    attributes = flipping();
    for (int i = tongue_parts(); i; i--) {
        draw_wide(0xE9);
        if (!next_row()) return;
    }
    draw_wide(0xEB);
    touches_shot(0x60);
}

static void show_long_tongue(void) {
    visible(16, 16);
    attributes = 2;
    draw_wide(0xCD);
    tile = 0xCF;
    for (int i = tongue_parts(); i; i--) {
        if (!next_row()) return;
        draw_wide(0xCF);
    }
    if (!next_row()) return;
    draw_wide(0x6F);
    touches_shot(0x40);
}

OBJECT(f_3_909A) { begin_tongue(); }
OBJECT(f_3_909D) { begin_tongue(); }
OBJECT(f_3_90A8) { show_short_tongue(); }
OBJECT(f_3_90AB) {
    set_reach(0x80, 0x80);
    if (frame_count & 1 || move_tongue(12)) show_short_tongue();
}
OBJECT(f_3_9125) { begin_tongue(); }
OBJECT(f_3_9128) { begin_tongue(); }
OBJECT(f_3_9133) { show_long_tongue(); }
OBJECT(f_3_9136) {
    set_reach(0x80, 0x80);
    if (frame_count & 3 || move_tongue(5)) show_long_tongue();
}

/* 71/72: a ball, aimed at the pilot */
static void show_ball(void) {
    if (!visible(16, 16)) {
        remove_object();
        return;
    }
    touches_shot(0x40);
    attributes = flipping();
    draw_wide(0xE7);
}

static void begin_ball(void) {
    aim_in_blocks();
    self.type++;
}

OBJECT(f_3_91B3) { begin_ball(); }
OBJECT(f_3_91B6) { begin_ball(); }
OBJECT(f_3_91BC) { show_ball(); }
OBJECT(f_3_91BF) { set_reach(0x80, 0x80); move_both(); show_ball(); }
ALSO(f_3_9072, f_3_90D3, f_3_915E, f_3_91CA, f_3_91CC)
#undef height
#undef rising
#undef script_at

/* ---- 5E/5F: two arms with claws ---- */
/* Each arm is a chain of joints, 20 bytes in work: 8 places relative to the shoulder (x, y),
 * then the angles of its first joint, each with a fraction: x, y, x fraction, y fraction. */
enum { JOINTS = 8, ANGLES = 16, ARM_SIZE = 20, LONGEST = 16 };
enum { TURN_X = 0x9417, TURN_X_FRACTION = 0x9419, TURN_Y = 0x941B, TURN_Y_FRACTION = 0x941D };

static void begin_claws(void) {
    clear_work();
    self.timer = 0;
    self.health = 0x40;
    self.speed_x = 8;
    self.speed_y = 3;
    self.type++;
}

OBJECT(f_3_91F3) { begin_claws(); }
OBJECT(f_3_91F6) { begin_claws(); }

/* a joint follows the one before */
static void drag(u8 *joint, u8 before) {
    s8 d = *joint - before;
    if (d < -LONGEST) *joint = before - LONGEST;
    else if (d < 0) ++*joint;
    else if (d < LONGEST) --*joint;
    else *joint = before + LONGEST;
}

static void turn_angle(u8 *angle, u8 *fraction, u8 by, u8 by_fraction) {
    u16 sum = (*angle << 8 | *fraction) + (by << 8 | by_fraction);
    *angle = sum >> 8;
    *fraction = sum;
}

static void move_arm(u8 *arm, int right) {
    u8 *angles = arm + ANGLES;
    turn_angle(&angles[0], &angles[2], rd(TURN_X + right), rd(TURN_X_FRACTION + right));
    arm[0] = sine_80(angles[0] + 0x40);
    turn_angle(&angles[1], &angles[3], rd(TURN_Y + right), rd(TURN_Y_FRACTION + right));
    arm[1] = sine_112(angles[1]);
    arm[0] += right ? 24 : -24;
    for (int i = 0; i < 2 * (JOINTS - 1); i++) drag(&arm[i + 2], arm[i]);
    u8 x = arm[2 * JOINTS - 2], y = arm[2 * JOINTS - 1];        /* the last one is the shoulder */
    for (int i = 0; i < JOINTS; i++) {
        arm[2 * i] -= x;
        arm[2 * i + 1] -= y;
    }
}

static void touch_arm(void) {
    if (boss_dies) return;
    u8 colours = attributes;
    hard_part(0x40);
    attributes = colours;
}

/* a claw above the pilot drops something */
static void drop_from_claw(void) {
    if (area < 2 || frame_count & 7 || screen_y >= 0x40 || (u8)(screen_x - shot_list[0] + 32) >= 64) return;
    u16 x = self.x;
    self.x = screen_y << 8 | screen_x;
    add_object(0x75);
    self.x = x;
}

static void draw_claw(void) {
    draw_wide(0xC9);
    screen_y += 16;
    draw_wide(0xCB);
    if (boss_dies) return;
    touch_arm();
    drop_from_claw();
}

static void run_arm(u8 *arm) {
    if (!self.blink && !boss_dies && !brightness_step) move_arm(arm, attributes >> 6 & 1);
    colour_when_hit();
    u8 x = screen_x, y = screen_y;
    int claw = area == 1 ? 2 : 0;       /* the first one has shorter arms... */
    for (int i = JOINTS - 2; i >= 0; i--) {
        int seen = shift_x(arm[2 * i]) && shift_y(arm[2 * i + 1]);
        if (seen) {
            touch_arm();
            if (i == claw) draw_claw();
            else draw_wide(0xC7);
        }
        screen_x = x;
        screen_y = y;
        if (seen && i == claw) break;   /* ...unless the claw is outside the picture */
    }
    sprites_to_list();
}

static void run_arms(void) {
    u8 x = screen_x;
    attributes = 0x42;
    screen_x += 24;
    run_arm(&work[0]);
    screen_x = x;
    attributes = 0x02;
    screen_x -= 24;
    run_arm(&work[ARM_SIZE]);
}

/* speed that leads away from the edges */
static u8 turned(u8 speed, u8 at, u8 least, u8 most) {
    return speed & 0x80 ? (at < least ? -speed : speed) : at >= most ? -speed : speed;
}

static void show_claws(void) {
    size(16, 16);
    if (darkness) return;
    find_on_screen();
    u8 x = screen_x, y = screen_y;
    run_arms();
    screen_x = x;
    screen_y = y;
    self.speed_x = turned(self.speed_x, x, 0x2C, 0xCC);
    self.speed_y = turned(self.speed_y, y, 0x17, 0x47);
    if (!boss_dies) {
        size(64, 48);
        if (!hard_part(0x20) && !self.blink) {
            size(16, 16);
            screen_y += 32;
            soft_part(0x10);
            screen_y = y;
        }
    }
    show_picture(self.timer >> 2);
}

OBJECT(f_3_920C) { show_claws(); }
OBJECT(f_3_920F) {
    set_reach(0x80, 0x80);
    int state = boss_state();
    if (state == GONE) return;
    if (state == FIGHTS && self.blink < HURT_FRAMES) {
        self.timer++;
        move_both();
        if (!(frame_count & 0x4F) && add_object(0x73) >= 0) play_sound(0x0E);
    }
    show_claws();
}
ALSO(f_3_923C, f_3_923E, f_3_92CB, f_3_93E0, f_3_941F, f_3_944C, f_3_947E)

/* 73/74: a small shot */
static void begin_slow_shot(void) {
    aim_slowly();
    self.type++;
}

static void show_slow_shot(void) {
    if (!visible(16, 16) || touches_shot(0x20)) {
        remove_object();
        return;
    }
    tile = 0x11;
    attributes = (time << 2 & 0xC0) | 1;
    draw_sprite();
}

OBJECT(f_3_94AB) { begin_slow_shot(); }
OBJECT(f_3_94AE) { begin_slow_shot(); }
OBJECT(f_3_94C2) { show_slow_shot(); }
OBJECT(f_3_94C5) { set_reach(0x80, 0x80); move_both(); show_slow_shot(); }

/* 75/76: what falls from a claw; its place is given in pixels */
static void begin_drop(void) {
    screen_x = self.x;
    screen_y = self.x >> 8;
    place_from_screen();
    aim_in_blocks();
    self.type++;
    self.timer = 64;
}

static void show_drop(void) {
    if (!visible(24, 24)) return;
    screen_y += 16;
    touches_shot(0x40);
    attributes = 1;
    draw_wide(0xEF);
    screen_y -= 16;
    draw_wide(0xED);
}

OBJECT(f_3_94F9) { begin_drop(); }
OBJECT(f_3_94FC) { begin_drop(); }
OBJECT(f_3_9511) { show_drop(); }
OBJECT(f_3_9514) {
    if (!--self.timer) {
        remove_object();
        return;
    }
    move_both();
    if (self.speed_y < 0x70) self.speed_y += 2;
    show_drop();
}
ALSO(f_3_94D0, f_3_94D2, f_3_9525)

/* ---- 60/61: sixteen that sit in the wall; one after the other comes out ---- */
#define part_health (&work[0x00])
#define part_x (&work[0x10])
#define part_y (&work[0x20])
#define part work[0x31]                 /* which one it is now */
#define plan_at work[0x32]
#define any_left work[0x33]
#define parts_left work[0x34]
enum { PARTS = 16 };
enum { WAKES, SHOOTS, WANDERS, SLEEPS }; /* self.state */
enum { PLAN = 0x99E3, WAY_BLOCKS = 0x99DB, WAY_SPEEDS = 0x99A5, PART_SITS = 0x9A22, PART_IS_GONE = 0x9A5F };

static void begin_parts(void) {
    self.health = 8;
    for (int i = 0; i < PARTS; i++) {
        part_health[i] = 8;
        part_x[i] = rd(0x9817 + i) + (camera_x >> 8);
        part_y[i] = rd(0x9827 + i) + (camera_y >> 8);
    }
    work[0x30] = any_left = parts_left = PARTS;
    part = plan_at = self.state = WAKES;
    self.timer = 15;
    self.type++;
}

OBJECT(f_3_97D8) { begin_parts(); }
OBJECT(f_3_97DB) { begin_parts(); }

/* two by two blocks of the background */
static void change_blocks(u16 looks, u8 attr) {
    source = word(looks);
    locate_object();
    name_x -= 2;
    name_y -= 2;
    draw_tiles();
    u8 at = self.block;
    blocks[at] = blocks[(u8)(at - 1)] = blocks[(u8)(at - 1 - ROW)] = blocks[(u8)(at - ROW)] = attr;
}

static void load_part(void) {
    u8 i = part & (PARTS - 1);
    self.x = part_x[i] << 8;
    self.y = part_y[i] << 8;
    self.health = part_health[i];
}

static void store_part(void) {
    u8 i = part & (PARTS - 1);
    part_x[i] = self.x >> 8;
    part_y[i] = self.y >> 8;
    part_health[i] = self.health;
}

static void next_part(void) {
    store_part();
    part++;
    self.timer = 31;
    self.state = WAKES;
}

/* the first direction from this one on that is free */
static void find_way(void) {
    for (int i = 0; i < 4; i++, self.direction++) {
        u16 at = WAY_BLOCKS + (self.direction & 3);
        if (!((blocks[(u8)(self.block + rd(at))] | blocks[(u8)(self.block + rd(at + 4))]) & 0x80)) return;
    }
}

/* the plan: pairs of a direction 1-4 or 5 = shoot, and how long */
static void follow_plan(void) {
    static const u8 ways[5] = {0, 1, 3, 2, 0};
    self.speed_x = self.speed_y = 0;
    u8 what;
    for (;;) {
        u8 at = plan_at;
        plan_at += 2;
        self.timer = rd(PLAN + 1 + at);
        what = rd(PLAN + at);
        if (what >= 1 && what <= 5) break;
        plan_at = 0;
    }
    if (what == 5) {
        self.state = SHOOTS;
        return;
    }
    self.direction = ways[what];
    find_way();
    u8 way = self.direction & 3;
    int faster = parts_left >= 8 ? 0 : parts_left >= 4 ? 1 : 2;
    self.speed_x = rd(WAY_SPEEDS + 1 + way) << faster;
    self.speed_y = rd(WAY_SPEEDS + way) << faster;
    self.state = WANDERS;
}

static void go_to_sleep(void) {
    self.timer = 15;
    self.state = SLEEPS;
}

/* it stands just between four blocks, in an odd column and row */
static int fits_in_wall(void) { return !((self.x | self.y) & 0xFF) && self.x & self.y & 0x100; }

static void wander(void) {
    if (fits_in_wall()) {
        if (self.timer) self.timer--;
        if (!self.timer) {
            go_to_sleep();
            return;
        }
    }
    move_both();
    if (stop_large_x(4, 4) || stop_large_y(4, 4)) {
        go_to_sleep();
        return;
    }
    if (!(frame_count & 0x4F) && (next_random() & 15) >= parts_left) add_object(0x7B);
}

static void show_part(void) {
    size(48, 48);
    set_colours(0, 0x9B54, 16);
    fix_picture();
    if (boss_dies) darken_boss();
    find_on_screen();
    if (!boss_dies && !self.blink && hit_by_shot(0x20)) {
        if (!self.health) {
            small_blast();
            parts_left--;
            next_part();
            return;
        }
        if (tile == 0x7F && self.state == SLEEPS) self.timer = 15;
    }
    attributes = 2;
    u8 shape = 0x50;
    if (self.state == WAKES && self.timer >= 16) {
        if (!(self.timer & 2)) return;
        attributes = 3;
        shape = 0x4D;
    } else if (self.state == WAKES) {
        tile = self.timer >> 2;
        shape = 0x50 - tile;
    } else if (self.state == SLEEPS) {
        shape = 0x4D + (self.timer >> 2);
    } else if (self.state == SHOOTS && self.timer >= 0x30) {
        attributes = 3;
    }
    draw_shape(shape);
}

static void run_parts(void) {
    u8 health = tile = self.health;
    self.health = any_left;             /* for the boss as a whole */
    if (boss_state() == GONE) return;
    self.health = health;
    if (!boss_dies) switch (self.state) {
    case WAKES:
        if (self.timer == 31) {
            self.blink = 0;
            int tries = PARTS;
            for (; load_part(), !self.health; part++)
                if (!--tries) {
                    part++;
                    any_left = 0;
                    return;
                }
            self.block = block_index();
            change_blocks(PART_IS_GONE, 0);
        }
        if (!--self.timer) follow_plan();
        break;
    case SHOOTS:
        if (!--self.timer) {
            go_to_sleep();
        } else if (self.timer < 0x30 && (self.timer & 15) == 8) {
            add_object(0x77);
            add_object(0x78);
            add_object(0x79);
        }
        break;
    case WANDERS:
        wander();
        break;
    default:
        if (!--self.timer) {
            change_blocks(PART_SITS, 0x80);
            next_part();
            return;
        }
    }
    show_part();
}

OBJECT(f_3_9837) {}
OBJECT(f_3_983A) { run_parts(); }
ALSO(f_3_9931, f_3_99AA, f_3_99D0, f_3_99F8, f_3_9A35, f_3_9A72, f_3_9A84, f_3_9AA0, f_3_9B46, f_3_9B64)
#undef part_health
#undef part_x
#undef part_y
#undef part
#undef plan_at
#undef any_left
#undef parts_left

/* 77-7A: three at once: to the pilot and to both sides of that */
enum { FAN_SPEEDS = 0x9BA0, STAR_TILES = 0x9BE8 };

static void begin_fan(u8 aside) {
    self.direction = aside;
    u8 way = (quarter_of_player() * 2 + aside) & 7;
    self.direction = way & 3;
    self.speed_x = rd(FAN_SPEEDS + 2 + way);
    self.speed_y = rd(FAN_SPEEDS + way);
    self.type = 0x7A;
}

OBJECT(f_3_9B6D) { begin_fan(0); }
OBJECT(f_3_9B70) { begin_fan(0); }
OBJECT(f_3_9B74) { begin_fan(1); }
OBJECT(f_3_9B77) { begin_fan(1); }
OBJECT(f_3_9B7B) { begin_fan(-1); }
OBJECT(f_3_9B7E) { begin_fan(-1); }

static void show_star(void) {
    if (!visible(16, 16)) {
        remove_object();
        return;
    }
    touches_shot(0x20);
    attributes = self.direction == 1 ? 0x43 : 0x03;
    tile = rd(STAR_TILES + self.direction);
    if (self.direction == 2) draw_group(MIRRORED_2);
    else draw_sprite();
}

OBJECT(f_3_9BAA) { show_star(); }
OBJECT(f_3_9BAD) { set_reach(0x80, 0x80); move_y_twice(); move_x_twice(); show_star(); }

/* 7B/7C: one that turns */
OBJECT(f_3_9BEC) { begin_slow_shot(); }
OBJECT(f_3_9BEF) { begin_slow_shot(); }
OBJECT(f_3_9C03) { self.direction = time & 3; show_star(); }
OBJECT(f_3_9C06) { move_both(); self.direction = time & 3; show_star(); }
ALSO(f_3_9B80, f_3_9BB8, f_3_9BBA, f_3_9C09, f_3_9C0B)

/* ---- 62/63: eight balls circle around it ---- */
static void begin_circler(void) {
    self.health = 0x80;
    self.state = self.timer = 0;
    self.speed_x = 0;
    self.speed_y = 8;
    self.type++;
}

OBJECT(f_3_9C12) { begin_circler(); }
OBJECT(f_3_9C15) { begin_circler(); }

static void draw_circle(void) {
    for (int i = 7; i >= 0; i--) {
        u8 angle = i * 32 + frame_count, x = screen_x, y = screen_y;
        if (shift_x(sine_112(angle + 0x40)) && shift_y(sine_112(angle + self.timer))) {
            if (!boss_dies) touches_shot(0x20);
            attributes = 2;
            draw_wide(0xA7);
        }
        screen_x = x;
        screen_y = y;
    }
}

static u8 speed_to(u16 to, u16 from) {
    u8 way = ((to >> 8) - (from >> 8)) << 1;
    return !way ? 0 : way & 0x80 ? -6 : 6;
}

OBJECT(f_3_9C2A) {}
OBJECT(f_3_9C2D) {
    int state = boss_state();
    if (state == GONE) return;
    if (state == FIGHTS && self.health) {
        if (!(frame_count & 0x3F)) {
            self.speed_x = speed_to(player.x, self.x);
            self.speed_y = speed_to(player.y, self.y);
        }
        move_y();
        if (stop_large_y(4, 6)) {
            self.state = 0;
            self.speed_y = self.speed_y & 0x80 ? 4 : -4;
        }
        move_x();
        stop_large_x(4, 6);
        if (!(frame_count & 15)) self.timer++;  /* the circle becomes an ellipse and so on */
    }
    visible(16, 16);
    draw_circle();
    if (!boss_dies && self.blink < HURT_FRAMES && self.health) {
        size(32, 32);
        if (hit_by_shot(0x20)) play_sound(0x11);
        if (!self.health) self.blink = 0xC0;
    }
    if (screen_y < 0x20 || screen_y >= 0xB0) {
        self.speed_y = screen_y < 0x20 ? 4 : -4;
        self.state = 0;
    }
    u8 step = time >> 3 & 7;
    screen_y += 24;
    show_picture(step ? step & 1 : 2);
}
ALSO(f_3_9CFB, f_3_9D08)

/* ---- 64/65: walks at the top and shoots downwards ---- */
enum { WALKS = 3, SHOOTS_MORE = 4, WAITS = 5 };
enum { WALK_PICTURES = 0x9F97, EYE_PLACES = 0x9F8F, EYE_COLOURS = 0x9F93, HARD_PARTS = 0x9F9B };

static void begin_walker(void) {
    self.health = 0x50;
    self.timer = 0x40;
    self.state = WAITS;
    self.speed_x = self.speed_y = 0;
    self.type++;
}

OBJECT(f_3_9D54) { begin_walker(); }
OBJECT(f_3_9D57) { begin_walker(); }

/* the less energy, the more */
static void boss_shoots(void) {
    if (self.health < 0x20 && !(frame_count & 0xC0)) return;
    u8 mask = self.health >= 0x40 ? 0x1F : self.health >= 0x20 ? 0x0F : 0x07;
    if (!(frame_count & mask)) throw(0x7D);
}

static void wait(void) {
    self.timer = 32;
    self.state = WAITS;
}

static void choose(void) {
    if (--self.timer) return;
    u8 r = next_random() & 15;
    if (r < 3) {
        self.timer = (next_random() & 0x30) + 16;
        self.state = r < 2 ? 2 : 1;
    } else {
        self.timer = (next_random() & 0x70) + 32;
        self.state = WALKS;
        self.direction = next_random();
    }
}

static void walk_boss(void) {
    int left = self.direction & 0x80;
    if (self.timer) {
        self.timer--;
    } else {
        if (!self.speed_x) {
            wait();
            return;
        }
        left = !left;                   /* it slows down */
    }
    self.speed_x += left ? -2 : 2;
    limit(&self.speed_x, 16);
    move_x();
    if (stop_large_x(8, 4)) {
        self.speed_x = -self.speed_x;
        self.direction = -self.direction;
    }
}

static void run_walker(void) {
    switch (self.state) {
    case 1: case 2: if (!--self.timer) wait(); break;
    case WALKS: walk_boss(); break;
    case SHOOTS_MORE: boss_shoots(); break;
    default: choose();
    }
    boss_shoots();
}

/* a list for each picture: width, height, x, y; $FF = end */
static void touch_hard_parts(u8 picture) {
    source = word(word(HARD_PARTS) + picture * 2);
    for (u16 at = source; rd(at) != 0xFF; at += 4) {
        u8 x = screen_x, y = screen_y;
        size(rd(at), rd(at + 1));
        screen_x += rd(at + 2);
        screen_y += rd(at + 3);
        hard_part(0x20);
        screen_x = x;
        screen_y = y;
        tile = picture;
    }
}

OBJECT(f_3_9D6E) {}
OBJECT(f_3_9D71) {
    int state = boss_state();
    if (state == GONE) return;
    if (state == FIGHTS) run_walker();
    visible(16, 16);
    u8 picture = tile = self.state == WALKS ? rd(WALK_PICTURES + (time >> 3 & 3)) : 0;
    if (!boss_dies) touch_hard_parts(picture);
    picture &= 3;
    u8 x = screen_x, y = screen_y;
    screen_x += rd(EYE_PLACES + picture);
    tile = time & 8 ? 0x81 : 0x71;
    attributes = 2;
    colour_when_hit();
    draw_group(MIRRORED_2);
    if (!boss_dies && !self.blink) {
        size(16, 16);
        screen_y += 16;
        soft_part(0x20);
    }
    screen_x = x - 32;
    screen_y = y + 16;
    show_picture(picture * 2);
    /* the quarter to the right of it has other colours */
    u8 last = (picture * 8 + 7) & 15;
    if (!self.blink && !boss_dies)
        for (int i = 0; i < 3; i++) set_colour(last - i, rd(EYE_COLOURS + 3 - i));
    else
        for (int i = 0; i < 4; i++) palette[last - i] = palette[(last - i - 4) & 15];
}
ALSO(f_3_9D7F, f_3_9E43)

/* 7D-7F: a bubble; it bursts */
static void begin_bubble(void) {
    self.timer = 8;
    self.state = 0x50;
    u8 a = frame_count & 0x3F;
    u8 angle = (a >= 0x20 ? 0x40 - a : a) + 0x30;       /* to and fro */
    self.speed_x = sine_80(angle + 0x40);
    self.speed_y = sine_32(angle);
    self.type++;
}

static void burst(void) {
    self.timer = 16;
    self.type++;
}

static void show_bubble(void) {
    if (!visible(16, 16)) {
        remove_object();
        return;
    }
    if (touches_shot(0x20)) {
        burst();
        return;
    }
    attributes = 2;
    u8 step = self.timer >> 1;
    tile = rd(0xA06E + step);
    if (step >= 2) draw_sprite();
    else draw_group(step ? MIRRORED_2 : WIDE_2);
}

OBJECT(f_3_9FD9) { begin_bubble(); }
OBJECT(f_3_9FDC) { begin_bubble(); }
OBJECT(f_3_A006) { show_bubble(); }
OBJECT(f_3_A009) {
    if (self.blink >= 0x30) {
        move_both();
    } else {
        move_y_twice();
        move_x_twice();
    }
    if (!--self.state) {
        burst();
        return;
    }
    if (self.timer && !--self.timer) {
        self.speed_x = halved(self.speed_x, 1);
        self.speed_y = halved(self.speed_y, 1);
    }
    show_bubble();
}

static void show_burst(void) {
    if (!--self.timer) {
        remove_object();
        return;
    }
    visible(16, 16);
    touches_shot(0x20);
    attributes = 2;
    tile = self.timer >= 8 ? 0xE1 : 0xF1;
    draw_group(MIRRORED_2);
}

OBJECT(f_3_A072) { show_burst(); }
OBJECT(f_3_A075) { show_burst(); }
ALSO(f_3_A032, f_3_A064)

/* ---- 66/67: the first form of the last one: only its head moves ---- */
#define mouth work[0]                   /* it is open so long */
#define mouth_waits work[1]

static void begin_head(void) {
    clear_work();
    self.health = 0x3C;
    self.state = self.timer = mouth = mouth_waits = 0;
    self.speed_x = self.speed_y = 0;
    self.x = camera_x + 0x800;
    self.y = (self.y & 0xFF) | (u8)((camera_y >> 8) + 5) << 8;
    self.type++;
}

OBJECT(f_3_A0A4) { begin_head(); }
OBJECT(f_3_A0A7) { begin_head(); }

static void hit_head(void) {
    size(40, 64);
    hard_part(0x30);
    if (self.blink) return;
    size(16, 16);
    u8 y = screen_y;
    screen_y += 32;
    soft_part(0x30);
    screen_y = y;
    if (self.blink) self.blink = 16;
}

static void draw_head(void) {
    visible(16, 16);
    if (!mouth) {
        if (mouth_waits) {
            mouth_waits--;
        } else if ((next_random() & 0x1F) == 10) {
            mouth = 32;
            mouth_waits = (next_random() & 0x60) + 32;
        }
    }
    if (mouth) mouth--;
    attributes = 2;
    draw_shape(rd(0xA1D3 + (mouth >> 3 & 3)));
}

/* the pilot cannot go up to it */
static void touch_top(void) {
    if (boss_dies) return;
    u8 x = screen_x, y = screen_y;
    size(240, 80);
    screen_x = 0x80;
    screen_y = 0x28;
    touches_shot(0x70);
    screen_x = x;
    screen_y = y;
}

OBJECT(f_3_A0D5) {}
OBJECT(f_3_A0D8) {
    int state = boss_state();
    if (state == GONE) return;
    if (state == FIGHTS && self.health && !boss_dies && !(frame_count & 3)) self.timer++;
    fix_picture();
    touch_top();
    u16 x = self.x, y = self.y;
    if (self.health && !boss_dies) {
        self.x += (s8)sine_80(self.timer + 0x40);
        self.y += (s8)sine_80(self.timer << 2);
        visible(16, 16);
        hit_head();
        if (!boss_dies && mouth == 16) throw(0x80);
    }
    draw_head();
    self.x = x;
    self.y = y;
    set_colours(0, 0xA257, 16);
    set_colours(24, 0xA257, 4);
    darken_boss();
}
ALSO(f_3_A113, f_3_A11C, f_3_A132, f_3_A16D, f_3_A183, f_3_A1D7, f_3_A213, f_3_A23A)

/* 80/81: comes out of its mouth and jumps */
static void begin_offspring(void) {
    if (object_slot >= 12) {
        remove_object();
        return;
    }
    self.timer = 10;
    self.speed_y = 32;
    self.speed_x = (next_random() & 0x3F) - 32;
    self.type++;
}

static void show_offspring(void) {
    size(24, 24);
    if (boss_dies) {
        remove_object();
        return;
    }
    if (!find_on_screen()) {
        if (!--self.timer) {
            remove_object();
            return;
        }
        self.speed_y = -self.speed_y;
    }
    if (touches_shot(0x40) && !(self.speed_y & 0x80)) self.speed_y = -self.speed_y;
    attributes = 2;
    draw_shape(rd(0xA2F5 + (time >> 2 & 3)));
}

OBJECT(f_3_A267) { begin_offspring(); }
OBJECT(f_3_A26A) { begin_offspring(); }
OBJECT(f_3_A288) { show_offspring(); }
OBJECT(f_3_A28B) {
    set_reach(0xC0, 0xC0);
    self.speed_y += 2;
    limit(&self.speed_y, 0x60);
    move_y();
    move_x();
    if (stop_x()) self.speed_x = -self.speed_x;
    show_offspring();
}
ALSO(f_3_A2A7, f_3_A2A9)
#undef mouth
#undef mouth_waits

/* ---- 68/69: its second form: comes down with a sword ---- */
#define figure work[0]                  /* its shape */
#define armour work[1]                  /* how it looks: that depends on its energy */
enum { COMES = 1, RESTS, STRIKES, STARES };

static void begin_warrior(void) {
    clear_work();
    self.health = 0xC0;
    self.state = RESTS;
    self.timer = 32;
    boss_dies = 0;
    self.speed_x = 0;
    self.speed_y = 8;
    armour = 2;
    self.type++;
    play_sound(0x37);
}

OBJECT(f_3_A2F9) { begin_warrior(); }
OBJECT(f_3_A2FC) { begin_warrior(); }

static void choose_deed(void) {
    self.state = COMES;
    self.timer = 64;
    if (quarter_of_player() != 2 || blocks_to_player() >= 5) return;
    u8 r = next_random() & 15;
    if (r == 15) {
        self.state = RESTS;
        self.timer = 32;
    } else if (r >= 6) {
        self.state = STRIKES;
        self.timer = 59;
    }
}

static void come_nearer(void) {
    if ((frame_count & 15) == 5) {
        u16 x = self.x, y = self.y;
        self.x -= 0x100;
        self.y += 0x200;
        aim_slowly();
        self.x = x;
        self.y = y;
        if (!self.speed_x) self.speed_x = (next_random() & 0x1F) - 16;
        if (!self.speed_y) self.speed_y = next_random() & 15;
    }
    if (!(frame_count & 8)) return;     /* step by step */
    move_y();
    stop_large_y(4, 6);
    move_x();
    stop_large_x(4, 6);
}

static void run_warrior(void) {
    if (!--self.timer) choose_deed();
    else if (self.state == STRIKES) { if (self.timer == 36) add_object(0x82); }
    else if (self.state != RESTS && self.state != STARES) come_nearer();
}

static void choose_figure(void) {
    armour = self.health >= 0x80 ? 1 : self.health >= 0x40 ? 2 : 0;
    if (self.state == RESTS) figure = armour * 2;
    else if (self.state == STRIKES) figure = armour * 3 + (self.timer < 36 ? 11 : self.timer < 42 ? 10 : 9);
    else figure = armour * 2 + (frame_count >> 4 & 1);
}

static void show_warrior(void) {
    visible(48, 56);
    choose_figure();
    if (!boss_dies && !self.blink) {
        u8 y = screen_y;
        screen_y -= 8;
        if (soft_part(0x40)) {
            self.blink = 16;
            play_sound(0x4B);
        }
        screen_y = y;
    }
    screen_y -= 24;
    attributes = 2;
    draw_shape(figure + 0x5E);
}

OBJECT(f_3_A325) {}
OBJECT(f_3_A328) {
    if (boss_state() == GONE) return;
    if (!boss_dies) run_warrior();
    else if (boss_dies >= 0x60 && !self.health) leave_with(GO_TO_ENDING);
    fix_picture();
    chr_background = 0x1C;
    show_warrior();
    set_colours(0, 0xA520, 16);
    set_colours(24, 0xA530, 4);
    darken_boss();
}
ALSO(f_3_A34D, f_3_A35A, f_3_A443, f_3_A488, f_3_A503)
#undef figure
#undef armour

/* 82/83: its sword: down, or slanting to a side; self.timer = length */
enum { SWORD_DOWN, SWORD_RIGHT, SWORD_LEFT };   /* self.speed_x */

static void begin_sword(void) {
    self.timer = self.state = 0;
    self.x -= 0x100;
    self.y -= 0x100;
    aim_in_blocks();
    s8 to = self.speed_x;
    self.speed_x = to >= 24 ? SWORD_RIGHT : to < -24 ? SWORD_LEFT : SWORD_DOWN;
    self.type++;
    play_sound(0x50);
}

static void show_sword(void) {
    visible(24, 24);
    u8 i = 0;
    do {
        attributes = self.speed_x == SWORD_RIGHT ? 0x40 : 0;
        tile = self.speed_x == SWORD_DOWN ? 0x71 : 0x81;
        draw_sprite();
        if (self.speed_x != SWORD_DOWN) screen_x += self.speed_x == SWORD_RIGHT ? 8 : -8;
        screen_y += 16;
        if (screen_y >= 0xE8) return;
    } while (++i < self.timer);
    touches_shot(0x40);
}

OBJECT(f_3_A534) { begin_sword(); }
OBJECT(f_3_A537) { begin_sword(); }
OBJECT(f_3_A566) { show_sword(); }
OBJECT(f_3_A569) {
    if (!(self.state & 0x80)) {
        if (++self.timer >= 7) self.state--;
    } else if (--self.timer & 0x80) {
        remove_object();
        return;
    }
    show_sword();
}
ALSO(f_3_A580)
