/* What the enemies of the side view have in common. */
#include "game.h"
#include "funcs.h"

/* For each kind: energy, damage that it does, the item that it leaves, and how often (of 256). */
#define VALUES 0xA359
enum { ENERGY, DAMAGE, ITEM, CHANCE };

static void choose_values(u8 kind) { enemy_values = word(VALUES) + kind * 4; }
static u8 value(int which) { return rd(enemy_values + which); }

void begin_enemy(u8 kind) {
    choose_values(kind);
    self.health = value(ENERGY);
    self.blink = 0;
    self.block = block_index();
    self.type++;
}

OBJECT(f_6_A2DA) { begin_enemy(rA); }
ALSO(f_6_A2EB)

/* -> it was hit and has no energy left */
int enemy_dies(u8 kind) {
    choose_values(kind);
    int hit = hit_by_shot(value(DAMAGE));
    tile = hit ? 0 : 0xFF;
    if (!hit || self.health) return 0;
    play_sound(0x1D);
    return 1;
}

ENTRY(f_6_A2FB, .keeps = A | ZERO, .scratch = {OBJECT_TEMPS}) { rA = enemy_dies(rA) ? 0xFF : 0; NZ(rA); }

void leave_item(u8 chance) {
    if (chance < value(CHANCE)) {
        int at = free_enemy_slot();
        if (at >= 0) {
            new_object = at;
            *(Object *)&objects[at] = self;
            objects[at] = value(ITEM);
        }
    }
    loud_explosion();
}

/* an enemy that the player has destroyed */
void destroy_enemy(void) {
    remove_enemy();
    leave_item(next_random());
}

/* ...one that comes from another enemy, not from the area's list */
void destroy_child(void) {
    remove_object();
    leave_item(next_random());
}

OBJECT(f_6_A338) { destroy_child(); }
OBJECT(f_6_A33E) { destroy_enemy(); }
OBJECT(f_6_A341) { leave_item(next_random()); }
OBJECT(f_6_A344) { leave_item(rA); }
OBJECT(f_6_A346) { leave_item(rA); }

/* One like this comes in at the left or right edge of the picture. -> there was room */
int add_at_edge(u8 speed) {
    int at = free_enemy_slot();
    ram[6] = speed;
    if (at < 0) return 0;
    new_object = at;
    Object *o = (Object *)&objects[at];
    *o = self;
    int right = next_random() & 0x40;
    if (right) speed = -speed;
    ram[6] = speed;
    o->x = camera_x + (right ? 15 : 1) * 0x100;
    o->speed_x = speed;
    return 1;
}

ENTRY(f_6_A28F, .keeps = A | ZERO, .scratch = {OBJECT_TEMPS}) { rA = add_at_edge(rA); NZ(rA); }

/* it cannot leave the water */
void stay_in_water(void) {
    if ((blocks[self.block] & 0xC0) == 0x40) return;
    self.y = (self.y & 0xFF00) + 0x100;
    self.block = block_index();
}

OBJECT(f_6_A2C5) { stay_in_water(); }

int player_is_left(void) { return (u16)(player.x - self.x) & 0x8000; }
