/* Object slots, creation of enemies, shots and hits, aiming. */
#include "game.h"
#include "funcs.h"

/* ---- slots ---- */
enum { TYPE_APPEARING = 1, TYPE_WAITING = 2, FIRST_ENEMY = 8, HISTORY = 64 };

void clear_objects(void) {              /* all but the player */
    for (int i = sizeof(Object); i < 256; i++) objects[i] = 0;
}

ENTRY(f_7_D6BD, .keeps = X | Y) { clear_objects(); rX = 0; }

/* From the offset X on: is there a free slot before the offset at $00? */
ENTRY(f_7_D6A9, .keeps = X | Y | ZERO) {
    for (;; rX += sizeof(Object)) {
        fZ = 0;
        if (!objects[rX]) return;
        fZ = rX == ram[0];
        if (fZ) return;
    }
}

/* everything but the type */
static void copy_to(u8 offset) { memcpy(&objects[offset + 1], &self.direction, sizeof(Object) - 1); }

ENTRY(f_7_D69A, .keeps = X | Y) {
    copy_to(rX);
    rX += sizeof(Object) - 1;
    rY = sizeof(Object);
}

/* a new object of type A where this one is; X = its offset, or A = 0 if there is no room */
enum { FIRST_NEW = 6 * sizeof(Object), LAST_NEW = 17 * sizeof(Object) };
ENTRY(f_7_D72B, .keeps = A | X | ZERO, .scratch = {0x100}) {
    u8 type = rA;
    for (rX = FIRST_NEW; objects[rX]; rX += sizeof(Object))
        if (rX == LAST_NEW) {
            rA = 0;
            NZ(rA);
            return;
        }
    copy_to(rX);
    objects[rX] = rA = type;
    NZ(rA);
}

static void vanish(void) { self.type = self.blink = 0; }
ENTRY(f_7_D6F6, .keeps = X | Y) { vanish(); }

/* An enemy comes from an entry in the area's list. The last 64 that were
 * killed are remembered and do not come back at once. */
#define LIST_INDEX(slot) ram[0xF8 + (slot)]
#define NO_ENTRY 0xFF

static void remember(u8 entry) { killed[++killed_count & (HISTORY - 1)] = entry; }

ENTRY(f_7_D6DE, .keeps = X | Y) {
    rY = object_slot;
    if (object_slot >= FIRST_ENEMY) {
        remember(LIST_INDEX(object_slot));
        rX = killed_count & (HISTORY - 1);
        LIST_INDEX(object_slot) = NO_ENTRY;
    }
    vanish();
}

/* ...but this one can come back */
ENTRY(f_7_D6FD, .keeps = X | Y) {
    rY = object_slot;
    LIST_INDEX(object_slot) = NO_ENTRY;
    vanish();
}

/* it waits outside the picture */
ENTRY(f_7_D6D2, .keeps = X | Y) {
    rX = object_slot;
    waiting_type[object_slot] = self.type;
    self.type = TYPE_WAITING;
}

void forget_enemies(void) {
    for (int i = 0; i < 10; i++) active_entries[i] = NO_ENTRY;
    for (int i = 0; i < HISTORY; i++) killed[i] = NO_ENTRY;
}

ENTRY(f_7_CB29, .keeps = X | Y) { forget_enemies(); rX = 0xFF; }

/* ---- creation ---- */
/* The list of an area: types (b7 = end), columns, rows. Each frame looks at up to 16
 * entries and creates at most one enemy, a little outside the picture. */
enum { ENEMY_LISTS = 0x23, TYPES_SEEN_ABOVE = 0xCAD1, TYPES_SEEN_SIDE = 0xCAFC, ENTRIES_PER_FRAME = 16, MARGIN = 6,
       CREATE_WIDTH = 0x1C, CREATE_HEIGHT = 0x1B, MODE_NO_ENEMIES = 0x0C, EDITED_LISTS = 0x7000, ENERGY = 0x20 };

static int is_active(u8 entry) {
    for (int i = 0; i < 10; i++) if (active_entries[i] == entry) return 1;
    for (int i = 0; i < HISTORY; i++) if (killed[i] == entry) return 1;
    return 0;
}

static void create(void) {
    if (is_active(next_entry)) return;
    hook_create();
    int slot = FIRST_ENEMY;
    while (slot < SLOTS && object[slot].type) slot++;
    object_slot = slot;
    if (slot == SLOTS) {        /* no room: as if it had been killed */
        killed_count++;
        hook_none_left();
        rX = killed_count & (HISTORY - 1);
        rA = next_entry;
        hook_none_left_mark();
        killed[rX] = rA;
        return;
    }
    object_offset = slot * sizeof(Object);
    waiting_type[slot] = rd((ppuctrl & CTRL_HIGH_SPRITES ? TYPES_SEEN_ABOVE : TYPES_SEEN_SIDE) + self.type);
    Object *o = &object[slot];
    *o = (Object){.type = TYPE_APPEARING, .x = (self.x & 0xFF00) | 0x80, .y = (self.y & 0xFF00) | 0x80,
                  .block = o->block, .more = o->more, .health = ENERGY};
    LIST_INDEX(slot) = next_entry;
}

/* callers checked: only the main loop */
ENTRY(f_7_C9CB, .scratch = {0x100, 0x01, 0x02, 0x03, 0x04, 0x05}) {
    if (game_mode & MODE_NO_ENEMIES) return;
    u16 types = EDITED_LISTS, columns = EDITED_LISTS + 0x100, rows = EDITED_LISTS + 0x200;
    if (!(editor_flags & 1)) {
        find_table(ENEMY_LISTS, 0x7A);
        source = word(source + (area & 15) * 2);
        types = word(source);
        columns = word(source + 2);
        rows = word(source + 4);
    }
    for (int i = 0; i < ENTRIES_PER_FRAME; i++) {
        u8 type;
        while ((type = rd(types + next_entry)) & 0x80) {
            if (!next_entry) return;
            next_entry = 0;
        }
        self.type = type;
        self.x = (self.x & 0xFF) | rd(columns + next_entry) << 8;
        fC = (((self.x >> 8) - (camera_x >> 8)) & 0x7F) + MARGIN >= CREATE_WIDTH;
        hook_create_column();
        if (!fC) {
            self.y = (self.y & 0xFF) | rd(rows + next_entry) << 8;
            fC = (((self.y >> 8) - (camera_y >> 8)) & 0x7F) + MARGIN >= CREATE_HEIGHT;
            hook_create_row();
            if (!fC) {
                create();
                next_entry++;
                return;
            }
        }
        next_entry++;
    }
}

/* ---- hits ---- */
/* The player and up to 5 shots, 3 bytes each: x, y, power. b7 of the power: it has hit something. */
typedef struct { u8 x, y, power; } Shot;
#define shots ((Shot *)shot_list)
enum { SHOTS = 6, HIT = 0x80, HARMLESS = 0x7F, BLINK_TIME = 8 };

ENTRY(f_7_D690, .keeps = X | Y) { memset(shot_list, 0, SHOTS * sizeof(Shot)); rX = 0xFF; }
ENTRY(f_7_D672, .keeps = X | Y) { rX = object_slot * 3; }

ENTRY(f_7_D66A, .keeps = X | Y) {
    rX = object_slot * 3;
    ram[0x7E + rX] = 0;
}

/* this object is a shot (or the player) with power A -> what became of the last one */
ENTRY(f_7_D67A, .keeps = A | X | Y | ZERO | NEGATIVE) {
    u8 power = rA;
    rX = object_slot * 3;
    rY = ram[0x7E + rX];
    hook_shot_placed();
    ram[0x7C + rX] = screen_x;
    ram[0x7D + rX] = screen_y;
    ram[0x7E + rX] = power & 0x7F;
    rA = rY;
    NZ(rA);
}

ENTRY(f_7_D706) {
    if (object_slot >= 1 && object_slot < SHOTS) ram[0x7E + (rX = object_slot * 3)] = 0;
    vanish();
}

/* does it touch the object? leaves its power in tile */
static int touches(int i, void (*wide)(void)) {
    if (!shots[i].power || shots[i].power & HIT) return 0;
    tile = shots[i].power;
    u8 x = shots[i].x - (u8)(screen_x - object_width / 2), y = shots[i].y - (u8)(screen_y - object_height / 2);
    rX = i * 3;
    fC = x >= object_width;
    fZ = x == object_width;
    wide();
    return (fZ || !fC) && y <= object_height;
}

/* -> number, or -1; mark is kept for when it is used up */
static int find_shot(u8 mark) {
    attributes = mark;
    for (int i = SHOTS - 1; i >= 0; i--)
        if (touches(i, hook_hit_shot)) return i;
    return -1;
}

/* A not 0: the shot is used up. -> A = 0: it was hit */
static void result(int i) {
    if (i >= 0 && attributes) shots[i].power = attributes | HIT;
    rX = i >= 0 ? i * 3 : 0xFD;
    rA = i >= 0 ? 0 : 0xFF;
    NZ(rA);
}

static void damage(u8 mark) {
    int i = find_shot(mark);
    if (i >= 0 && tile != HARMLESS) {
        int alive = self.health >= tile;
        self.health = alive ? self.health - tile : 0;
        play_sound(alive ? 0x36 : 0x1D);
        self.blink = BLINK_TIME;
    }
    result(i);
}

#define HIT_TEMPS 0x100, 0x01
ENTRY(f_7_D571, .keeps = A | X | Y | ZERO | NEGATIVE, .scratch = {HIT_TEMPS}) { damage(rA); }
ENTRY(f_7_D5EB, .keeps = A | X | Y | ZERO | NEGATIVE, .scratch = {HIT_TEMPS}) { result(find_shot(rA)); }
ENTRY(f_7_C066, .keeps = A | X | Y | ZERO | NEGATIVE, .scratch = {HIT_TEMPS}) { damage(rA); if (!rA) play_sound(0x0C); }
ENTRY(f_7_C069, .keeps = A | X | Y | ZERO | NEGATIVE, .scratch = {HIT_TEMPS}) {
    result(find_shot(rA));
    if (!rA) play_sound(0x0D);
}
ALSO(f_7_D5A7)

/* the same for the player alone: does the enemy touch them? */
ENTRY(f_7_D5F9, .keeps = A | X | Y | ZERO | NEGATIVE, .scratch = {HIT_TEMPS}) {
    u8 x = rX;
    attributes = rA;
    int hit = touches(0, hook_hit_player);
    if (hit) shots[0].power = attributes | HIT;
    rX = x;
    rA = hit ? 0 : 0xFF;
    NZ(rA);
}

/* what was hit blinks */
ENTRY(f_7_D657, .keeps = X | Y) { if (self.blink) attributes = (attributes & 0xFC) | (time & 3); }

/* ---- directions ---- */
#define COLUMN(at) ((u8)((at) >> 8))

/* Speed from the place at $00, $01 to the one at $02, $03. */
enum { AIM_SHORT = 0xCF8E, AIM_LONG = 0xCFCF };         /* 64 slopes: speed along the short and long side */

static void aim(u8 from_x, u8 from_y, u8 to_x, u8 to_y) {
    u8 dx = from_x >= to_x ? from_x - to_x : to_x - from_x, dy = from_y >= to_y ? from_y - to_y : to_y - from_y;
    int flat = dy < dx, slope = 0x40;
    if (dx != dy) {
        int rest = flat ? dy : dx, longer = flat ? dx : dy;
        slope = 0;
        for (int bit = 0x20; bit; bit >>= 1) {
            rest <<= 1;
            if (rest >= longer) rest -= longer, slope += bit;
        }
    }
    u8 shorter = rd(AIM_SHORT + slope), along = rd(AIM_LONG + slope);
    u8 x = flat ? along : shorter, y = flat ? shorter : along;
    self.speed_x = from_x >= to_x ? -x : x;
    self.speed_y = from_y >= to_y ? -y : y;
}

#define AIM_TEMPS 0x100, 0x01, 0x04, 0x05
ENTRY(f_7_CF07, .scratch = {AIM_TEMPS}) { aim(ram[0], ram[1], ram[2], ram[3]); }

ENTRY(f_7_C039, .scratch = {AIM_TEMPS, 0x02, 0x03}) { aim(COLUMN(self.x), COLUMN(self.y), COLUMN(player.x), COLUMN(player.y)); }

/* in which quarter around the object is the player? */
static u8 quarter(u8 dx, u8 dy) {
    static const u8 quarters[4] = {1, 0, 2, 3};
    return quarters[((dx - dy) >> 6 & 1) << 1 | ((dx + dy) >> 6 & 1)];
}

ENTRY(f_7_D03B, .keeps = A | X | Y, .scratch = {0x02}) { rA = rX = quarter(ram[0], ram[1]); }
ENTRY(f_7_C0BA, .keeps = A | X | Y, .scratch = {0x100, 0x01, 0x02}) {
    rA = rX = quarter(COLUMN(player.x) - COLUMN(self.x), COLUMN(player.y) - COLUMN(self.y));
}

/* distance to the player in blocks, the longer way */
static u8 blocks_between(u16 a, u16 b) { u8 d = COLUMN(a) - COLUMN(b); return d & 0x80 ? -d : d; }

ENTRY(f_7_C0FC, .keeps = A | X | Y) {
    tile = blocks_between(player.x, self.x);
    rA = blocks_between(player.y, self.y);
    if (rA < tile) rA = tile;
}

/* the direction that is pressed, 0-7 */
#define PAD_DIRECTIONS 0xD102
void read_direction(void) { pad_direction = rd(PAD_DIRECTIONS + (held[0] & 15)); }
ENTRY(f_7_D0F7, .keeps = X | Y) { read_direction(); rX = held[0] & 15; }

/* three sines of other strengths; X = the angle within a quarter */
static void scaled_sine(u16 table, u8 angle) {
    rY = angle;
    rX = angle & 0x7F;
    if (rX >= 0x40) rX = 0x80 - rX;
    rA = rd(table + rX);
    if (angle & 0x80) rA = -rA;
    NZ(rA);
}
enum { SINES_32 = 0xCE08, SINES_112 = 0xCE67, SINES_80 = 0xCEC6 };

ENTRY(f_7_CDED, .keeps = A | X | Y | ZERO | NEGATIVE) { scaled_sine(SINES_32, rA); }
ENTRY(f_7_CE4C, .keeps = A | X | Y | ZERO | NEGATIVE) { scaled_sine(SINES_112, rA); }
ENTRY(f_7_CEAB, .keeps = A | X | Y | ZERO | NEGATIVE) { scaled_sine(SINES_80, rA); }
ENTRY(f_7_C096, .keeps = A | X | Y | ZERO | NEGATIVE) { scaled_sine(SINES_32, rA + 0x40); }
ENTRY(f_7_C09C, .keeps = A | X | Y | ZERO | NEGATIVE) { scaled_sine(SINES_112, rA + 0x40); }
ENTRY(f_7_C099, .keeps = A | X | Y | ZERO | NEGATIVE) { scaled_sine(SINES_80, rA + 0x40); }
