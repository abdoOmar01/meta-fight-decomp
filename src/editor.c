/* A tool of the developers that is still in the game: it places enemies on the
 * map. The list was in memory that only their cartridge had ($7000-$72FF). */
#include "game.h"
#include "funcs.h"

enum { TYPES = 0x7000, COLUMNS = 0x7100, ROWS = 0x7200, FREE = 0xFF };
enum { TYPE_STEPS = 0xE91A, STEPS = 0xE92A, SPEEDS_X = 0xEA0D, SPEEDS_Y = 0xEA0B, FULL_TEXT = 0xE9DD };
#define COLUMN (self.x >> 8 & 0x7F)
#define LINE (self.y >> 8 & 0x7F)

static void set_entry(u8 i, u8 type, u8 x, u8 y) {
    wr(TYPES + i, type);
    wr(COLUMNS + i, x);
    wr(ROWS + i, y);
}

static int is_free(u8 i) { return rd(TYPES + i) & 0x80; }

/* the last one takes its place */
static void remove_entry(u8 i) {
    editor_type = rd(TYPES + i);
    u8 last = 0;
    while (is_free(--last)) set_entry(last, FREE, FREE, FREE);
    set_entry(i, rd(TYPES + last), rd(COLUMNS + last), rd(ROWS + last));
    set_entry(last, FREE, FREE, FREE);
}

static void say_full(void) {
    do {
        wait_frame();
        attributes = 0;
        screen_x = 0x10;
        screen_y = 0x20;
        source = word(FULL_TEXT);
        draw_text();
        sprites_to_list();
    } while (!pressed_once[0]);
}

/* B: an enemy here, or none any more */
static void place_enemy(void) {
    if (!(pressed[0] & BUTTON_B)) return;
    self.x = COLUMN << 8 | 0x80;
    self.y = LINE << 8 | 0x80;
    for (int i = 0; i < 256; i++) {
        if (is_free(i) || (rd(COLUMNS + i) & 0x7F) != COLUMN || (rd(ROWS + i) & 0x7F) != LINE) continue;
        remove_entry(i);
        return;
    }
    for (int i = 0; i < 256; i++) {
        if (!is_free(i)) continue;
        set_entry(i, editor_type, self.x >> 8, self.y >> 8);
        return;
    }
    say_full();
}

/* A and a direction */
static void choose_type(void) {
    if (held[0] & BUTTON_A) editor_type += rd(STEPS + rd(TYPE_STEPS + (pressed[0] & 15)));
}

/* else the cursor moves, always to the middle of a block */
static void move_cursor(void) {
    if (held[0] & BUTTON_A) return;
    if ((self.x & 0xFF) == 0x80 && (self.y & 0xFF) == 0x80) read_direction();
    self.speed_x = rd(SPEEDS_X + pad_direction);
    self.speed_y = rd(SPEEDS_Y + pad_direction);
    move_y_twice();
    move_x_twice();
}

static void set_size(void) {
    object_width = 16;
    object_height = 8;
}

static void draw_cursor(void) {
    set_size();
    centre_camera();
    if (!find_on_screen()) return;
    screen_x -= 4;
    attributes = 0;
    draw_hex(editor_type);
    screen_x = 0x18;
    screen_y = 0x20;
    draw_hex(COLUMN);
    screen_x += 4;
    draw_hex(LINE);
    sprites_to_list();
}

/* every other one in each picture */
static void draw_entries(void) {
    set_size();
    u16 x = self.x, y = self.y;
    self.x = self.y = 0x80;
    for (int i = (time >> 3 ^ time) & 1; i < 256; i += 2) {
        if (is_free(i)) continue;
        tile = rd(TYPES + i);
        u8 number = tile;
        self.x = rd(COLUMNS + i) << 8 | 0x80;
        if ((((self.x >> 8) - (camera_x >> 8)) & 0x7F) >= 16) continue;
        self.y = rd(ROWS + i) << 8 | 0x80;
        if ((((self.y >> 8) - (camera_y >> 8)) & 0x7F) >= 16) continue;
        if (!find_on_screen()) continue;
        screen_x -= 4;
        attributes = 1;
        draw_hex(number);
        sprites_to_list();
    }
    self.x = x;
    self.y = y;
}

void run_editor(void) {
    self.x = (self.x & 0xFF00) | 0x80;
    self.y = (self.y & 0xFF00) | 0x80;
    for (;;) {
        wait_frame();
        move_cursor();
        place_enemy();
        choose_type();
        draw_cursor();
        draw_entries();
        scroll_map();
        fade();
        if (darkness > 8) break;
        if (pressed_once[0] & BUTTON_START) leave_with(GO_TO_EDITOR);
        time++;
        frame_count++;
    }
    clear_objects();
    forget_enemies();
    object_offset = 0;
    store_object();
}

ENTRY(f_7_E8C1, .waits = 1, .scratch = {TEMPS, MAP_TEMPS}) { run_editor(); }
ALSO(f_7_E904, f_7_E933, f_7_E9E8, f_7_EA16, f_7_EA57, f_7_EAA7)
