/* Shared declarations of the decompiled game.
 *
 * Variables of the original live in emulated RAM, because code that is not
 * decompiled yet uses them too. Their names come from ram_names in
 * config/meta-fight.yaml (generated into gen/vars.h). */
#ifndef GAME_H
#define GAME_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>
#include "nes.h"
#include "decomp.h"
#include "vars.h"

typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int8_t s8;
typedef int16_t s16;

/* ---- hardware ---- */
enum {
    PPUCTRL = 0x2000, PPUMASK = 0x2001, PPUSTATUS = 0x2002, PPUSCROLL = 0x2005, PPUADDR = 0x2006, PPUDATA = 0x2007,
    OAMADDR = 0x2003, OAMDMA = 0x4014, JOY1 = 0x4016, JOY2 = 0x4017,
};
enum { MAP_CONTROL, MAP_CHR_SPRITES, MAP_CHR_BACKGROUND, MAP_CODE };      /* registers of the MMC1 */
void mapper_set(int reg, uint8_t value);                                /* runtime/mmc1.c */
enum { CTRL_NMI = 0x80, CTRL_HIGH_SPRITES = 0x20, CTRL_COLUMNS = 0x04 };          /* ppuctrl; b2 = addresses go on in steps of 32 */
#define MASK_SHOW 0x1E                                  /* ppumask: background and sprites, up to the left edge */

static inline u16 word(u16 a) { return rd(a) | rd(a + 1) << 8; }

enum {
    BUTTON_A = 0x80, BUTTON_B = 0x40, BUTTON_SELECT = 0x20, BUTTON_START = 0x10,
    BUTTON_UP = 0x08, BUTTON_DOWN = 0x04, BUTTON_LEFT = 0x02, BUTTON_RIGHT = 0x01,
};

/* ---- objects ---- */
/* One of 18. */
typedef struct {
    u8 type;
    u8 direction;               /* 0 down, $40 right, $80 up, $C0 left */
    u16_t x, y;                 /* in 1/256 blocks */
    u8 speed_x, speed_y;
    u8 block;                   /* where it is in the ring of block attributes */
    u8 blink;                   /* it was hit */
    u8 state, timer, more, health;
} Object;
#define object ((Object *)objects)
#define player object[0]
#define self (*(Object *)&ram[0x46])     /* the code of an object works on this copy */

#define SLOTS 18

/* zero page temporaries of the original, for .scratch */
#define TEMPS 0x100, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
/* ...where it keeps its place in the unpacked map */
#define MAP_TEMPS 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38

/* ---- game.c ---- */
enum { MODE_EDITOR = 1, MODE_BOSS = 2 };                /* game_mode */
enum { HAS_HOVER = 4 };                                 /* equipment */
#define SIDE_VIEW (area & 8)
void load_object(void);                 /* the one at object_offset -> self */
void store_object(void);
void run_object(void);
void save_checkpoint(void);
void restore_checkpoint(void);
enum { GO_THROUGH_DOOR = 1, GO_ON_AFTER_DEATH, GO_TO_EDITOR, GO_TO_WEAPONS, GO_TO_BOSS, GO_TO_ENDING, GO_TO_BOSS_PLACE };   /* next_action */
void leave_with(u8 what);               /* the picture becomes dark, then this comes */
#define BLACK 0x0F
enum { BRIGHTER = 0x80, DARKER = 0x40, PAUSED = 0x01 };         /* brightness_step */
void fade_in(void);
void fade_out(void);
void fade(void);                        /* one step per frame */
void darken(u8 colour);                 /* by tile */

/* ---- title.c, ending.c, editor.c ---- */
void load_colours(u16 at, int count);   /* -> full_palette */
void unpack_screen(u8 number);
void new_screen(u8 number);
void show_entering(void);
int show_continue(void);                /* -> the player wants to end the game */
void show_lives(void);
void show_weapons(void);
void show_base_sinking(void);
void show_ending(void);
void run_editor(void);

/* ---- objects.c ---- */
void clear_objects(void);
void forget_enemies(void);              /* those that were killed can come back */
void read_direction(void);              /* pad_direction */

/* ---- map.c ---- */
void scroll_map(void);                  /* draws what the camera has reached */

/* ---- camera.c ---- */
#define ROW 17                          /* blocks in a row of the ring of blocks */
void scroll_to_camera(void);
void centre_camera(void);
u8 block_index(void);
void change_block(u8 attr);
void remove_block(void);

/* ---- move.c ---- */
int stop_x(void);                       /* -> it touches a wall */
int stop_y(void);
void move_x(void);                      /* by its speed */
void move_y(void);
void move_x_twice(void);
void move_y_twice(void);
enum { WALL_X = 0x80, WALL_Y = 0x40 };  /* walls_hit */

/* ---- sound.c ---- */
void play_sound(u8 number);
void stop_sound(void);
void play_area_music(void);

/* ---- math.c ---- */
u8 multiply(u8 a, u8 b);                /* a * b / 256, nearly */
u8 multiply_signed(u8 a, u8 b);         /* a has a sign; a * b / 128 */
u8 sine(u8 angle);                      /* -127..127 */
u8 cosine(u8 angle);
u8 next_random(void);
u8 to_bcd(u8 n);

/* ---- vram.c ---- */
void locate_name(void);                 /* name_x, name_y -> vram_address */
void locate_attribute(void);
enum { QUEUE_ROW = 0, QUEUE_ATTRIBUTES = 0x40, QUEUE_COLUMN = 0x80 };
void queue_begin(u8 kind);
void queue_byte(u8 value);
void queue_end(void);
void run_vram_queue(void);
void draw_tiles(void);
u8 wrap_row(u8 row, int negative);
u8 write_text(u8 from);
void write_number(u8 n);
void write_digit(u8 n);
void unpack_picture(void);              /* from source, straight to the video memory */
void empty_screen(void);

/* ---- sprites.c ---- */
enum { MIRRORED_2 = 1, WIDE_2, MIRRORED_3, WIDE_3, SQUARE, WIDE_4, HIGH_2 };
void sprites_to_list(void);
void draw_sprite(void);
void draw_group(int kind);
void draw_shape(u8 number);
void draw_shape_of(u8 number);          /* ...in the table at source */
void draw_text(void);
void draw_hex(u8 n);
int find_on_screen(void);               /* -> it is visible */

/* ---- system.c ---- */
void map_bank(u8 bank);
void find_table(u8 which, u8 variable); /* bank << 4 | number; its address goes to a variable in the zero page */
void show_screen(void);
void hide_screen(void);
void enable_nmi(void);
void disable_nmi(void);
void wait_frame(void);
void hide_sprites(void);
void black_palette(void);

#endif
