/* What enemies of the side view throw and shoot. */
#include "game.h"
#include "funcs.h"

static void shot_sound(void) { play_sound(0x23); }
OBJECT(f_6_9E8F) { shot_sound(); }

static void end_shot(void) {
    small_explosion();
    remove_object();
}

/* they are all drawn as one sprite */
static void show_shot(u8 number, u8 colours) {
    attributes = colours;
    tile = number;
    draw_sprite();
}

/* ---- grenades: they fly in a bow and explode after some time ---- */
static void begin_grenade(u8 speed) {
    set_speed(speed);
    self.block = block_index();
}

static u8 upwards(u8 spread, u8 least) { return (next_random() & spread) + least; }

OBJECT(f_6_9E95) {}
OBJECT(f_6_9E98) {
    self.direction = new_direction;
    self.timer = 0x70;
    begin_grenade(new_speed);
    self.type = 0x39;
    shot_sound();
}
ALSO(f_6_9EAF)

OBJECT(f_6_9EB0) {}
OBJECT(f_6_9EB3) {
    self.direction = upwards(0x1F, 0xB0);
    self.timer = 0x70;
    begin_grenade(0x28);
    self.type++;
    play_sound(0x25);
}
ALSO(f_6_9ED0)

static void end_grenade(void) {
    big_explosion();
    play_sound(0x27);
    remove_object();
}

/* found: the size is set */
static void show_grenade(void) {
    if (!find_on_screen()) {
        remove_object();
        return;
    }
    screen_y += 3;
    if (touches_player(0x40)) end_grenade();
    else show_shot(0x6D, 1);
}

/* In the last frame it keeps the size of what came before it. */
static void grenade_size(void) { if (self.timer != 1) object_width = object_height = 16; }

OBJECT(f_6_9ED1) { object_width = object_height = 16; show_grenade(); }
OBJECT(f_6_9ED4) {
    set_reach(0x80, 0x80);
    fall(2);
    if (!--self.timer) {
        end_grenade();
        return;
    }
    grenade_size();
    show_grenade();
}
ALSO(f_6_9EF6, f_6_9EFE, f_6_9F1F)

/* ---- an egg: something comes out ---- */
OBJECT(f_6_9F2A) {}
OBJECT(f_6_9F2D) {
    self.direction = upwards(0x0F, 0xB8);
    self.timer = 0x50;
    begin_grenade(0x18);
    self.type++;
    play_sound(0x25);
}
ALSO(f_6_9F4A)

static void hatch(void) {
    big_explosion();
    play_sound(0x27);
    begin_enemy(6);
    self.type = TYPE_HATCHED;
    self.state = 1;
    self.speed_y = -24;
    self.speed_x = player_is_left() ? -17 : 17;
    self.timer = self.direction = self.more = 0;
}

static void show_egg(void) {
    if (!find_on_screen()) {
        wait_outside();
        return;
    }
    screen_y += 3;
    if (touches_player(0x40)) hatch();
    else show_shot(0x6D, 0);
}

OBJECT(f_6_9F4B) { object_width = object_height = 16; show_egg(); }
OBJECT(f_6_9F4E) {
    set_reach(0x80, 0x80);
    fall(2);
    if (!--self.timer) {
        hatch();
        return;
    }
    grenade_size();
    show_egg();
}
ALSO(f_6_9F70, f_6_9F78, f_6_9F99)

OBJECT(f_6_A0E7) {}
OBJECT(f_6_A0EA) {
    self.speed_x = self.speed_y = 0;
    self.x += 8;
    self.y += 8;
    self.timer = 10;
    self.block = block_index();
    self.type++;
    shot_sound();
}
ALSO(f_6_A112)

static void show_falling_egg(void) {
    if (!visible(16, 16)) remove_object();
    else if (touches_player(0x20)) hatch();
    else show_shot(0xDA, 0);
}

OBJECT(f_6_A113) { show_falling_egg(); }
OBJECT(f_6_A116) {
    set_reach(0x80, 0x80);
    if (self.timer) {
        self.timer--;
    } else if (fall(3)) {
        hatch();
        return;
    }
    show_falling_egg();
}
ALSO(f_6_A12E, f_6_A150)

/* ---- shots ---- */
/* aimed at the player */
OBJECT(f_6_9FCB) {}
OBJECT(f_6_9FCE) {
    self.type++;
    find_on_screen();
    ram[0] = screen_x;
    ram[1] = screen_y;
    ram[2] = shot_list[0];
    ram[3] = shot_list[1];
    hook_aim();
    aim(ram[0], ram[1], ram[2], ram[3]);
}

static void show_aimed_shot(void) {
    if (!visible(8, 8)) {
        remove_object();
        return;
    }
    touches_player(0x0C);
    show_shot(0x25, 0);
}

OBJECT(f_6_9FEA) { show_aimed_shot(); }
OBJECT(f_6_9FED) {
    set_reach(0x40, 0x40);
    move();
    if (walls_hit) end_shot();
    else show_aimed_shot();
}
ALSO(f_6_9FFA)

/* the others all look alike */
static void show_small_shot(u8 size, u8 power, int by_shots) {
    if (!visible(size, size)) {
        remove_object();
        return;
    }
    if (by_shots) touches_shot(power);
    else touches_player(power);
    show_shot(0x54, 0);
}

/* it drops something to a random side */
OBJECT(f_6_A020) {}
OBJECT(f_6_A023) {
    u8 r = next_random() & 0x0F;
    self.speed_x = r & 1 ? -(r >> 1) : r >> 1;
    self.type++;
    shot_sound();
}
ALSO(f_6_A037)

OBJECT(f_6_A038) { show_small_shot(8, 8, 0); }
OBJECT(f_6_A03B) {
    set_reach(0x40, 0x40);
    /* one block around the player it ends, too */
    if (fall(2) || !((u16)(player.x - self.x) >> 8 || (u16)(player.y - self.y) >> 8)) end_shot();
    else show_small_shot(8, 8, 0);
}
ALSO(f_6_A054)

/* thrown so that it reaches the player, if they are near enough */
#define THROWS 0xA0DC           /* direction for each distance in blocks */
OBJECT(f_6_A07A) {}
OBJECT(f_6_A07D) {
    u8 far = (u16)(player.x - self.x) >> 8, d = far & 0x80 ? -far : far;
    if (d >= 10) return;
    self.direction = rd(THROWS + d);
    if (far & 0x80) self.direction = 0x80 - self.direction;
    set_speed(0x30);
    self.type++;
    shot_sound();
}
ALSO(f_6_A0A6)

OBJECT(f_6_A0A7) { show_small_shot(12, 0x20, 0); }
OBJECT(f_6_A0AA) {
    set_reach(0x40, 0x40);
    if (fall(2)) end_shot();
    else show_small_shot(12, 0x20, 0);
}
ALSO(f_6_A0B9, f_6_A0D9)

/* a fountain, through walls */
OBJECT(f_6_A182) {}
OBJECT(f_6_A185) {
    self.direction = upwards(0x1F, 0xB0);
    self.timer = 0x40;
    begin_grenade(0x20);
    self.type++;
}
ALSO(f_6_A19D)

static void show_fountain(void) {
    if (!visible(16, 16)) remove_object();
    else if (touches_player(0x10)) end_shot();
    else show_shot(0x54, 0);
}

OBJECT(f_6_A19E) { show_fountain(); }
OBJECT(f_6_A1A1) {
    set_reach(0x80, 0x80);
    if (!--self.timer) {
        remove_object();
        return;
    }
    self.speed_y += 2;
    move_x();
    move_y();
    show_fountain();
}
ALSO(f_6_A1BD, f_6_A1BF)

/* in the direction and with the speed that the enemy gave it */
OBJECT(f_6_A1E2) {}
OBJECT(f_6_A1E5) {
    begin_grenade(self.timer);
    self.type++;
    shot_sound();
}
ALSO(f_6_A1F2)

OBJECT(f_6_A1F3) { show_small_shot(8, 8, 1); }
OBJECT(f_6_A1F6) {
    set_reach(0x40, 0x40);
    if (fall(2)) end_shot();
    else show_small_shot(8, 8, 1);
}
ALSO(f_6_A205, f_6_A225)

OBJECT(f_6_A228) {}
OBJECT(f_6_A22B) {
    self.direction = new_direction;
    begin_grenade(new_speed);
    self.type++;
    shot_sound();
}
ALSO(f_6_A23D)

OBJECT(f_6_A23E) { show_small_shot(8, 0x20, 1); }
OBJECT(f_6_A241) {
    set_reach(0x40, 0x40);
    move();
    if (walls_hit) end_shot();
    else show_small_shot(8, 0x20, 1);
}
ALSO(f_6_A24E, f_6_A26E)
