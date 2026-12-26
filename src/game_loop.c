/* Start of the program, and what follows what: title, rooms, menus, ending. */
#include "game.h"
#include "funcs.h"

#define DARK (darkness > 8)
enum { LIVES = 2, FULL_HEALTH = 0xFF, NO_ACTION = 0 };
enum { SOUND_ENTER_AREA = 0x01, SOUND_PAUSE = 0x18, SOUND_DOOR = 0x38, SOUND_SAME_AREA = 0x39, SOUND_DEATH = 0x3D };

/* The game is a chain of stages. Each begins with something that waits for frames, and ends
 * with the number of the next. A quick save goes on at the beginning of its stage. */
enum { TITLE, STORY, SHOW_LIVES, SHOW_ROOM, PLAY, EDITOR, NEXT_AREA, CONTINUE, WEAPONS, BASE_SINKS, ENDING };

/* ---- rooms ---- */
/* The room where the player (self) is, behind the dark screen. */
static int enter_room(void) {
    boarding = squats = 0;
    choose_pictures();
    load_room_colours();
    black_palette();
    empty_screen();
    centre_camera();
    draw_map();
    if (game_mode & MODE_BOSS) draw_boss_picture();
    choose_sprite_size();
    next_entry = 0;
    object_offset = 0;
    store_object();
    find_blocks();
    clear_shots();
    return SHOW_ROOM;
}

static int enter_area(void) {
    clear_objects();
    forget_enemies();
    return enter_room();
}

static int begin_life(void) {
    show_lives();
    game_mode = brightness_step = next_action = gun_power = hovering = 0;
    self.speed_x = self.speed_y = 0;
    self.health = tank_health = FULL_HEALTH;
    return enter_area();
}

static int begin_game(void) {
    lives = LIVES;
    go_to_start();
    for (int i = 0; i < 3; i++) ammunition[i] = 0;
    hover_fuel = 0;
    player_kind = 0xFF;
    self.type = TYPE_TANK;
    save_checkpoint();
    return SHOW_LIVES;
}

static int show_room(void) {
    fade_in();
    return game_mode & MODE_EDITOR ? EDITOR : PLAY;
}

/* ---- a frame of the game ---- */
/* The developers' program had these on the second controller. */
#define DEVELOPER_KEYS 0xFFF3
static void use_developer_keys(void) {
    if (!(rd(DEVELOPER_KEYS) & 0x40)) return;
    if (pressed_once[1] & BUTTON_A) bosses_beaten = 0xFF;
    else if (pressed_once[1] & BUTTON_UP) leave_with(GO_TO_EDITOR);
    else if (pressed_once[1] & BUTTON_B) gun_power = 0xFF;
}

static int leave_room(void);

static int play(void) {
    wait_frame();
    run_objects();
    scroll_map();
    fade();
    create_enemies();
    draw_gauges();
    shimmer();
    if (DARK) return leave_room();
    if (pressed_once[0] & BUTTON_START) {
        if (!(game_mode & MODE_BOSS)) {
            leave_with(GO_TO_WEAPONS);
            return PLAY;
        }
        brightness_step ^= PAUSED;
        play_sound(SOUND_PAUSE);
    }
    use_developer_keys();
    return PLAY;
}

/* ---- the picture is dark: next_action ---- */
static int go_through_door(void) {
    u8 from = area;
    self.speed_x = self.speed_y = 0;
    use_door();
    set_x(0x80);
    set_y(0x80);
    self.type = SIDE_VIEW && !player_kind ? TYPE_PILOT : TYPE_PLAYER;
    save_checkpoint();
    if (area == from) {
        play_sound(SOUND_SAME_AREA);
        return enter_room();
    }
    clear_objects();
    forget_enemies();
    if (SIDE_VIEW && from >= 8) {
        play_sound(SOUND_ENTER_AREA);
        return NEXT_AREA;
    }
    play_sound(SOUND_DOOR);
    return enter_room();
}

static int go_on_after_death(void) {
    stop_sound();
    play_sound(SOUND_DEATH);
    if (--lives & 0x80) return CONTINUE;
    restore_checkpoint();
    play_area_music();
    return SHOW_LIVES;
}

/* column and row for each area: where its boss was */
#define BOSS_PLACES 0xC4AF
static int go_to_boss_place(void) {
    u16 at = BOSS_PLACES + (area & 7) * 2;
    self.x = rd(at) << 8 | 0x80;
    self.y = rd(at + 1) << 8 | 0x80;
    save_checkpoint();
    return enter_room();
}

static int leave_room(void) {
    object_offset = 0;
    load_object();
    switch (next_action) {
    case GO_THROUGH_DOOR:
        return go_through_door();
    case GO_ON_AFTER_DEATH:
        return go_on_after_death();
    case GO_TO_EDITOR:                  /* or back */
        game_mode = (game_mode ^ MODE_EDITOR) & (0xFF ^ MODE_BOSS);
        return enter_room();
    case GO_TO_WEAPONS:
        play_sound(SOUND_PAUSE);
        return WEAPONS;
    case GO_TO_BOSS:
        game_mode |= MODE_BOSS;
        return enter_room();
    case GO_TO_ENDING:
        stop_sound();
        bosses_beaten = 0;
        clear_objects();
        return BASE_SINKS;
    case GO_TO_BOSS_PLACE:
        return go_to_boss_place();
    default:
        game_mode = 0;
        return enter_room();
    }
}

/* ---- the stages ---- */
static void clear_memory(void) {
    memset(ram, 0, 0x800);
    ram[0x3F3] = 0x01;                  /* so the start knows whether the memory has been cleared */
    ram[0x3F4] = 0x23;
    ppuctrl = 0x30;                     /* background tiles from the second half, high sprites */
    wr(PPUCTRL, ppuctrl);
    ppumask = 0x06;
    wr(PPUMASK, ppumask);
    area = 8;
}

static int run_stage(int stage) {
    switch (stage) {
    case TITLE:
        stop_sound();
        area = (choose_start() + 8) & 15;
        return STORY;
    case STORY:
        show_story();
        return begin_game();
    case SHOW_LIVES:
        return begin_life();
    case SHOW_ROOM:
        return show_room();
    case PLAY:
        return play();
    case EDITOR:
        object_offset = 0;
        load_object();
        run_editor();
        return leave_room();
    case NEXT_AREA:
        show_entering();
        play_area_music();
        return enter_room();
    case CONTINUE:
        if (show_continue()) return TITLE;
        play_area_music();
        area |= 8;
        return begin_game();
    case WEAPONS:
        show_weapons();
        play_sound(SOUND_PAUSE);
        return enter_room();
    case BASE_SINKS:
        show_base_sinking();
        return ENDING;
    default:
        show_ending();
        clear_memory();
        return TITLE;
    }
}

void play_from(int stage) {
    for (;;) {
        save_point(stage);
        stage = run_stage(stage);
    }
}

/* ---- start ---- */
static void wait_for_vertical_blank(void) {
    while (!(rd(PPUSTATUS) & 0x80)) {
        CYC(7);
        SYNC(0xFB1C);
    }
}

ENTRY(f_7_FFF4, .endless = 1) {
    fI = 1;
    fD = 0;
    rS = 0xFF;
    wr(PPUCTRL, 0);
    wr(PPUMASK, 0);
    wr(0x4010, 0);                      /* no samples */
    wr(JOY2, 0x40);                     /* the sound unit causes no interrupts */
    wait_for_vertical_blank();          /* the picture unit needs two frames */
    wait_for_vertical_blank();
    wr(0xFFFF, 0x80);
    mapper_set(MAP_CONTROL, 0x1E);
    stop_sound();
    ppuctrl = 0x30;
    wr(PPUCTRL, ppuctrl);
    ppumask = 0x06;
    wr(PPUMASK, ppumask);
    if (ram[0x3F3] != 0x01 || ram[0x3F4] != 0x23) clear_memory();
    play_from(TITLE);
}
ALSO(f_7_C227, f_7_C260, f_7_C279, f_7_C298, f_7_C29B, f_7_C29D, f_7_C2B8, f_7_C2BA, f_7_C32F)
ALSO(f_7_C332, f_7_C335, f_7_C338, f_7_C33B, f_7_C33E, f_7_C341, f_7_C344, f_7_C346, f_7_C395)
ALSO(f_7_EFFA, f_7_F00E, f_7_F4BF, f_7_FB07, f_7_FB0C)

/* the original's table of jumps to the functions above and in the other files */
ALSO(f_7_C015, f_7_C018, f_7_C01E, f_7_C024, f_7_C027, f_7_C030, f_7_C03C, f_7_C03F, f_7_C042)
ALSO(f_7_C04B, f_7_C04E, f_7_C06F, f_7_C08D, f_7_C09F, f_7_C0AB, f_7_C0B1, f_7_C0B4, f_7_C0C0)
ALSO(f_7_C0CC, f_7_C0CF, f_7_C0D2, f_7_C0D5, f_7_C0D8, f_7_C0DB, f_7_C0E1, f_7_C0E7, f_7_C0EA)
ALSO(f_7_C0ED, f_7_C0F0, f_7_C0F3, f_7_C0F6, f_7_C0F9, f_7_C102, f_7_C108, f_7_C10B, f_7_C117)
ALSO(f_7_C126, f_7_C129, f_7_C12F, f_7_C138, f_7_C147, f_7_C14A, f_7_C150, f_7_C15C, f_7_C162)
ALSO(f_7_C165, f_7_C168, f_7_C16E, f_7_C174, f_7_C17A, f_7_C17D, f_7_C180, f_7_C183, f_7_C18C)
ALSO(f_7_C198, f_7_C1AD, f_7_C1B3, f_7_C1B6, f_7_C1BC, f_7_C1C5, f_7_C1CB, f_7_C1CE, f_7_C1D1)
ALSO(f_7_C1E3, f_7_C1E6, f_7_C1E9, f_7_C1EC, f_7_C1FB, f_7_C201, f_7_C20D, f_7_C213, f_7_C216)
