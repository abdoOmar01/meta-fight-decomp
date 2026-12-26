/* What lies around in the side view: items, and gates that open. */
#include "game.h"
#include "funcs.h"

/* ---- items ---- */
/* self.state: 0, 2 a little energy, or for hovering (1, 3 much), 4, 5 the same for..., 6-8 ammunition */
static void begin_item(u8 kind) {
    self.state = kind;
    self.type = TYPE_ITEM;
    self.timer = 0xFF;
    self.block = block_index();
}

OBJECT(f_6_9C0D) { begin_item(0); }
OBJECT(f_6_9C10) { begin_item(0); }
OBJECT(f_6_9C14) { begin_item(1); }
OBJECT(f_6_9C17) { begin_item(1); }
OBJECT(f_6_9C1B) { begin_item(2); }
OBJECT(f_6_9C1E) { begin_item(2); }
OBJECT(f_6_9C22) { begin_item(3); }
OBJECT(f_6_9C25) { begin_item(3); }
OBJECT(f_6_9C29) { begin_item(4); }
OBJECT(f_6_9C2C) { begin_item(4); }
OBJECT(f_6_9C30) { begin_item(5); }
OBJECT(f_6_9C33) { begin_item(5); }
OBJECT(f_6_9C37) { begin_item(6); }
OBJECT(f_6_9C3A) { begin_item(6); }
OBJECT(f_6_9C3E) { begin_item(7); }
OBJECT(f_6_9C41) { begin_item(7); }
OBJECT(f_6_9C45) { begin_item(8); }
OBJECT(f_6_9C48) { begin_item(8); }
ALSO(f_6_9C4C)

enum { ITEM_TILES = 0x9CFD, ITEM_COLOURS = 0x9D06, ITEM_VARIABLES = 0x9D0F, ITEM_VALUES = 0x9D23, MOST_AMMUNITION = 99 };
#define IN_WALL (blocks[self.block] & 0x80)

/* variables: address of a list of addresses; values: how much each kind adds */
void take_item(u16 variables, u16 values) {
    source = word(word(variables) + self.state * 2);
    int sum = rd(source) + rd(values + self.state);
    wr(source, sum > 0xFF ? 0xFF : sum);
    for (int i = 0; i < 3; i++)
        if (ammunition[i] > MOST_AMMUNITION) ammunition[i] = MOST_AMMUNITION;
    play_sound(self.state >= 6 ? 0x40 : self.state & 1 ? 0x3F : 0x2C);
    remove_enemy();
}

static void show_item(void) {
    if (IN_WALL) return;
    if (!visible(16, 16)) {
        wait_outside();
    } else if (touches_player(0)) {
        take_item(ITEM_VARIABLES, ITEM_VALUES);
    } else if (self.timer >= 32 || !(time & 1)) {
        tile = rd(ITEM_TILES + self.state);
        u8 colours = rd(ITEM_COLOURS + self.state);
        attributes = colours == 4 ? time >> 1 & 3 : colours;
        draw_group(SQUARE);
    }
}

OBJECT(f_6_9C59) { show_item(); }
OBJECT(f_6_9C5C) {
    if (IN_WALL) return;
    if (!(frame_count & 3) && !--self.timer) remove_enemy();
    else show_item();
}
ALSO(f_6_9C6E, f_6_9CAD, f_6_9CFA)

/* ---- gates ---- */
/* Three blocks high. A gate with a lock beside it only opens with the key; then a bit
 * in open_locks is set for good. */
enum { CLOSED = 1, OPENS, OPEN, CLOSES };       /* self.state */
enum { GATE_BLOCK = 0x9E81, LOCKED_GATE_BLOCK = 0x9E88, NO_BLOCK = 0x9E12, LOCK_TILE = 0x8E };

static void begin_gate(void) {
    self.timer = 0;
    self.state = CLOSED;
    self.block = block_index();
    self.type++;
}

OBJECT(f_6_9D2C) { begin_gate(); }
OBJECT(f_6_9D2F) { begin_gate(); }

/* one block of it appears or disappears, counted from below */
static void change_gate(int number, u8 attr) {
    u16 y = self.y;
    u8 block = self.block;
    self.y -= number * 0x100;
    self.block -= number * ROW;
    change_block(attr);
    play_sound(0x41);
    self.y = y;
    self.block = block;
}

static void run_gate(int touched) {
    switch (self.state) {
    case CLOSED:
        if (touched) self.state = OPENS;
        break;
    case OPENS:
        self.timer++;
        if (self.timer == 0x40) {
            self.state = OPEN;
        } else if (self.timer == 0x10 || self.timer == 0x20 || self.timer == 0x30) {
            source = word(NO_BLOCK);
            change_gate((self.timer >> 4) - 1, 0);
        }
        break;
    case CLOSES:
        if (!--self.timer) self.state = CLOSED;
        else if (self.timer == 0x10 || self.timer == 0x20 || self.timer == 0x30) change_gate((self.timer >> 4) - 1, 0x80);
        break;
    default:
        if (!touched) self.state = CLOSES;
    }
}

/* lock_x: where the lock is, 0 = without one */
static void show_gate(u16 looks, u8 lock, int lock_x) {
    source = word(looks);
    if (!visible(16, 16)) {
        let_go();
        return;
    }
    if (open_locks & lock) {
        object_width = object_height = 48;
        screen_y -= 16;
        int touched = touches_player(0);
        tile = touched ? 0 : 0xFF;
        run_gate(touched);
        return;
    }
    if (!lock_x) return;
    screen_x += lock_x;
    if (equipment & HAS_KEY && touches_player(0)) {
        play_sound(0x44);
        open_locks |= lock;
        return;
    }
    attributes = 1;
    tile = LOCK_TILE;
    draw_group(SQUARE);
}

OBJECT(f_6_9D3D) {}
OBJECT(f_6_9D40) { show_gate(GATE_BLOCK, 1, 0); }
OBJECT(f_6_9D50) {}
OBJECT(f_6_9D53) { show_gate(LOCKED_GATE_BLOCK, 2, -16); }
OBJECT(f_6_9D63) {}
OBJECT(f_6_9D66) { show_gate(LOCKED_GATE_BLOCK, 4, 16); }
ALSO(f_6_9D74)
