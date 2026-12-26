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
#define LAST_ENEMY (15 * sizeof(Object))         /* as an offset in objects */

/* types of the side view */
enum {
    TYPE_APPEARING = 1, TYPE_WAITING, TYPE_TANK, TYPE_TANK_EXPLODES,
    TYPE_TANK_DIVES = 0x08, TYPE_TANK_CORNER, TYPE_TANK_DOOR_RIGHT = 0x0D, TYPE_TANK_DOOR_LEFT = 0x10,
    TYPE_GUN = 0x13, TYPE_MISSILE = 0x15, TYPE_THUNDER = 0x17, TYPE_THREE_WAY = 0x19,
    TYPE_PILOT = 0x1B, TYPE_PILOT_DIES, TYPE_PILOT_BOARDS, TYPE_PILOT_DOOR_RIGHT, TYPE_PILOT_DOOR_LEFT = 0x21,
    TYPE_PILOT_SHOT = 0x2A, TYPE_ITEM = 0x35, TYPE_PUFF = 0x4B, TYPE_BURST = 0x4D,
    FIRST_ENEMY_TYPE = 0x54, TYPE_HATCHED = 0x63,
};

/* the pilot seen from above */
enum { TYPE_PLAYER = 3 };

/* where the player has left the tank */
#define parked_x (*(u16_t *)&parked_tank[0])
#define parked_y (*(u16_t *)&parked_tank[2])
#define parked_area parked_tank[4]
#define parked_direction parked_tank[5]

static inline void set_x(u8 within_block) { self.x = (self.x & 0xFF00) | within_block; }
static inline void set_y(u8 within_block) { self.y = (self.y & 0xFF00) | within_block; }

/* zero page temporaries of the original, for .scratch */
#define TEMPS 0x100, 0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F
#define OBJECT_TEMPS TEMPS, 0x9B, 0x9C
/* The code of an object: called for one of its types, only to draw it or also to move it. */
#define OBJECT(fn) ENTRY(fn, .scratch = {OBJECT_TEMPS})
/* ...where it keeps its place in the unpacked map */
#define MAP_TEMPS 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38

/* ---- game.c ---- */
enum { MODE_EDITOR = 1, MODE_BOSS = 2, MODE_GUARD = 4, MODE_DYING = 8 };        /* game_mode */
enum { HAS_GUN_2 = 1, HAS_GUN_3 = 2, HAS_HOVER = 4, HAS_KEY = 8 };                      /* equipment */
enum { CAN_HOVER = 1, CAN_DIVE = 2, UP_WALLS = 4, UP_CEILINGS = 8 };                    /* upgrades */
enum { MISSILES, THUNDER, THREE_WAY };                                                  /* weapon */
#define SIDE_VIEW (area & 8)
void load_object(void);                 /* the one at object_offset -> self */
void store_object(void);
void run_object(void);
void run_objects(void);
void find_blocks(void);                 /* in which one each object is */
void save_checkpoint(void);
void restore_checkpoint(void);
enum { GO_THROUGH_DOOR = 1, GO_ON_AFTER_DEATH, GO_TO_EDITOR, GO_TO_WEAPONS, GO_TO_BOSS, GO_TO_ENDING, GO_TO_BOSS_PLACE };   /* next_action */
void leave_with(u8 what);               /* the picture becomes dark, then this comes */
#define BLACK 0x0F
enum { BRIGHTER = 0x80, DARKER = 0x40, TAKES_REWARD = 0x02, PAUSED = 0x01 };     /* brightness_step */
void load_room_colours(void);
void choose_pictures(void);
void choose_sprite_size(void);
void shimmer(void);
void draw_gauges(void);
void use_door(void);                    /* area and place change to those behind it */
void fade_in(void);
void fade_out(void);
void fade(void);                        /* one step per frame */
void darken(u8 colour);                 /* by tile */
void darken_three(u8 first);
void flash_background(void);
void restore_background(void);
void black_background(void);

/* ---- game_loop.c ---- */
void play_from(int stage) __attribute__((noreturn));

/* ---- title.c, ending.c, editor.c ---- */
void load_colours(u16 at, int count);   /* -> full_palette */
void unpack_screen(u8 number);
void new_screen(u8 number);
u8 choose_start(void);                  /* title -> area to begin with, from 0 */
void show_story(void);
void draw_boss_picture(void);
void show_entering(void);
int show_continue(void);                /* -> the player wants to end the game */
void show_lives(void);
void show_weapons(void);
void show_base_sinking(void);
void show_ending(void);
void run_editor(void);

/* ---- objects.c ---- */
void clear_objects(void);
int free_slot(int first, int last);     /* -> its offset in objects, or -1 */
int free_enemy_slot(void);
int add_object(u8 type);                /* where this one is -> offset or -1 */
void copy_to(u8 offset);                /* all but the type */
void remove_object(void);
void remove_enemy(void);                /* ...and it does not come back soon */
void let_go(void);                      /* ...but this one does */
void wait_outside(void);                /* until it comes into the picture */
void clear_shots(void);
u8 place_shot(u8 power);                /* this object does damage -> b7: it has hit something, b0-6 ... that does damage */
void forget_shot(void);
void remove_shot(void);
int touches_shot(u8 mark);              /* not 0: the shot is used up, and gets damage itself */
int hit_by_shot(u8 mark);               /* ...and this object loses energy */
int touches_player(u8 power);
void colour_when_hit(void);
void aim(u8 from_x, u8 from_y, u8 to_x, u8 to_y);       /* -> speed */
void aim_at_player(void);
void aim_in_blocks(void);               /* ...roughly */
u8 quarter_of_player(void);
u8 blocks_to_player(void);              /* the longer way */
u8 sine_32(u8 angle);                   /* tables: -32..32 and so on */
u8 sine_80(u8 angle);
u8 sine_112(u8 angle);
u8 quarter(u8 dx, u8 dy);               /* in which direction is that? */
void create_enemies(void);              /* those that the picture comes near to */
void forget_enemies(void);              /* those that were killed can come back */
void read_direction(void);              /* pad_direction */

/* ---- map.c ---- */
void draw_map(void);                    /* the whole picture */
void scroll_map(void);                  /* draws what the camera has reached */

/* ---- camera.c ---- */
#define ROW 17                          /* blocks in a row of the ring of blocks */
void go_to_start(void);                 /* of the area */
void scroll_to_camera(void);
void centre_camera(void);
u8 block_index(void);
void change_block(u8 attr);
void remove_block(void);
void clear_block(void);                 /* if it is solid */
int is_door(u8 attr);
int is_door_below(u8 attr);
int is_ladder(u8 attr);
int is_cover(u8 attr);                  /* a roof, seen from above */
int in_water(u8 attr);                  /* deadly water takes all energy */
void follow_camera(void);
int glide(void);                        /* -> it is still moving */

/* ---- move.c ---- */
int stop_x(void);                       /* -> it touches a wall */
int stop_y(void);
void move_x(void);                      /* by its speed */
void move_y(void);
void move_x_twice(void);
void move_y_twice(void);
void slow_down(void);
int stop_large_x(u8 width, u8 height);  /* half of its size in quarters of a block */
int stop_large_y(u8 width, u8 height);
static inline void set_reach(u8 x, u8 y) { reach_x = x; reach_y = y; }

/* ---- motion.c ---- */
enum { WALL_X = 0x80, WALL_Y = 0x40 };  /* walls_hit */
void move(void);                        /* -> walls_hit */
void move_twice(void);
int fall(u8 weight);
int lands(void);                        /* falls -> it lies on the ground now */
void move_and_bounce(void);
void patrol(void);                        /* to and fro */
u8 turn_further(void);                          /* by self.more -> direction */
void turn_at_floor(void);
void choose_slope(void);                /* self.more: how flat the way to the player is */
void face(u8 attr);                     /* attributes for where it goes */
int copy_object(void);                  /* -> its offset or -1 */
int shoot(void);                        /* an object of new_type -> there was room */
int shoot_sometimes(void);
u8 half_pixels_x(void);                 /* to the player, in 2 pixels */
u8 half_pixels_y(void);

/* ---- pilot.c, tank.c, weapons.c ---- */
void wait_for_picture(void);            /* an enemy outside */
void align_camera(void);
int leave_tank(void);
u8 on_ice(void);
void draw_tank(void);
void fire(void);
void small_explosion(void);
void big_explosion(void);
void loud_explosion(void);
void take_item(u16 variables, u16 values);

/* ---- top_player.c ---- */
void draw_roof(void);                   /* where one hides the object */
void blast(void);
void small_blast(void);

/* ---- side_common.c ---- */
void begin_enemy(u8 kind);
int enemy_dies(u8 kind);
void destroy_enemy(void);
void destroy_child(void);
void leave_item(u8 chance);
int add_at_edge(u8 speed);
void stay_in_water(void);
int player_is_left(void);

/* ---- sound.c ---- */
#define SOUND_BANK 5
void play_sound(u8 number);
void sound_frame(void);
void silence(void);
void stop_sound(void);
void play_area_music(void);

/* ---- math.c ---- */
u8 multiply(u8 a, u8 b);                /* a * b / 256, nearly */
u8 multiply_signed(u8 a, u8 b);         /* a has a sign; a * b / 128 */
u8 sine(u8 angle);                      /* -127..127 */
u8 cosine(u8 angle);
void limit(u8 *speed, u8 most);
void set_speed(u8 speed);                /* in the object's direction */
u8 pixels_x(void);                      /* to the player */
u8 pixels_y(void);
u8 next_random(void);
u8 to_bcd(u8 n);

/* ---- vram.c ---- */
void locate_name(void);                 /* name_x, name_y -> vram_address */
void locate_attribute(void);
void locate_object(void);               /* -> name_x, name_y */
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
int visible(u8 width, u8 height);       /* -> find_on_screen for an object of this size */
void place_from_screen(void);           /* the reverse */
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
