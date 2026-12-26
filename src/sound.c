/* Sound: requests from the game, and the driver that plays music and effects. */
#include "game.h"
#include "funcs.h"

#define REQUESTS 8

/* each sound once per frame, up to 8 */
void play_sound(u8 number) {
    sound_wanted = number;
    for (int i = REQUESTS - 1; i >= 0; i--) {
        if (sound_requests[i] == number) return;
        if (!sound_requests[i]) { sound_requests[i] = number; return; }
    }
}

ENTRY(f_7_EC26, .keeps = X | Y) { play_sound(rA); }

/* ---- the driver ---- */
/* Nine tracks share the 4 voices of the NES. Where several want the same voice, the
 * track with the highest number is heard, and the others go on silently. A track is a
 * list of notes and commands:
 *
 *   00-7F t    note, t frames long          80-9F t    rest
 *   A0 v       volume and tone              A1 s       sweep
 *   B0 n a     back to a, n times           B1 n a     the same, for a loop around it
 *   C0, C1     normal, slurred notes        C2 ...     envelope, see set_envelope
 *   C3         sets sound_cue               D0 d p     vibrato
 *   D1 n       detune                       E0 a, E1   call, return
 *   F0         end */
enum { TRACKS = 9, SONGS = 0xBC3F, PITCHES = 0x83E1, VOICE_REGISTERS = 0x4000, VOICES_ON = 0x4015 };
enum { VOLUME, SWEEP, PITCH, LENGTH, TRIANGLE = 8 };    /* registers of a voice */
enum { VOICE = 0x03, SOUNDS = 0x40, SLURRED = 0x80 };   /* track_flags */
enum { ENVELOPE = 0x80, KEEPS_ON = 0x40, DONE = 0x20, STEADY = 0x10 };      /* envelope_flags; b0-3 speed */
enum { VIBRATO = 0x80, DOWNWARDS = 0x40, JUMPS = 0x10 };                    /* vibrato; b0-3 depth */
#define RISES 0x20              /* envelope_level, for STEADY */

void silence(void) {
    sound_cue = 0;
    for (int i = 0; i < 0xB4; i++) ram[0x700 + i] = 0;
    wr(VOICES_ON, 0);
}

/* for each track of the song: number, flags, volume, sweep, address */
static void start_song(u8 number) {
    u16 at = word(SONGS + (u8)(number * 2));
    wr(VOICES_ON, 0x0F);
    for (u8 y = 0, t; !((t = rd(at + y)) & 0x80); ) {
        track_flags[t] = rd(at + ++y);
        track_volume[t] = rd(at + ++y);
        track_sweep[t] = rd(at + ++y);
        track_low[t] = rd(at + ++y);
        track_high[t] = rd(at + ++y);
        y++;
        track_wait[t] = 1;
        inner_count[t] = outer_count[t] = vibrato[t] = envelope_flags[t] = 0;
        track_stack[t] = 0x80 + t * 9;
    }
}

static void set_voice(int t, int reg, u8 value) { wr(VOICE_REGISTERS + (u8)(track_flags[t] << 2) + reg, value); }

static void set_level(int t, int heard) { if (heard) set_voice(t, VOLUME, sound_level); }

static void run_vibrato(int t) {
    if (!(vibrato[t] & VIBRATO)) return;
    if (!vibrato_wait[t]) {
        u8 depth = vibrato[t] & 0x0F, by = vibrato[t] & JUMPS ? depth : 1;
        int down = vibrato[t] & DOWNWARDS;
        vibrato_offset[t] += down ? -by : by;
        if (vibrato_offset[t] == (u8)(down ? -depth : depth)) vibrato[t] ^= DOWNWARDS;
        vibrato_wait[t] = vibrato_period[t];
    }
    vibrato_wait[t]--;
    set_voice(t, PITCH, track_detune[t] + track_pitch[t] + vibrato_offset[t]);
}

/* either steadily louder or softer, or a list of values: 0 $80 n = go on with number n, 0 0 = end */
static void run_envelope(int t) {
    if (!(envelope_flags[t] & ENVELOPE) || envelope_flags[t] & DONE) return;
    if (envelope_flags[t] & STEADY) {
        if (envelope_at[t]) {
            envelope_at[t]--;
            return;
        }
        envelope_at[t] = envelope_flags[t] & 0x0F;
        int rises = envelope_level[t] & RISES;
        if ((envelope_level[t] & 0x0F) == (rises ? 0x0F : 0)) {
            envelope_flags[t] |= DONE;
            return;
        }
        envelope_level[t] += rises ? 1 : -1;
        sound_level = envelope_level[t] & (0xFF ^ RISES);
    } else {
        u16 list = envelope_low[t] | envelope_level[t] << 8;
        sound_level = envelope_low[t];
        while (!rd(list + envelope_at[t])) {
            if (!(rd(list + (u8)(envelope_at[t] + 1)) & 0x80)) {
                envelope_flags[t] |= DONE;
                return;
            }
            envelope_at[t] = rd(list + (u8)(envelope_at[t] + 2));
        }
        sound_level = rd(list + envelope_at[t]++);
    }
    set_level(t, 1);
}

/* v: $80 none; $1x steady; else the address of a list follows. b6: it goes on from note to note.
 * -> bytes used */
static int set_envelope(int t, u16 at) {
    u8 v = rd(at);
    envelope_flags[t] = v ^ ENVELOPE;
    envelope_at[t] = 0;
    if (v & 0x80) return 1;
    if (v & STEADY) {
        envelope_level[t] = track_volume[t] |= 0x10;
        envelope_at[t] = v & 0x0F;
        return 1;
    }
    envelope_low[t] = rd(at + 1);
    envelope_level[t] = rd(at + 2);
    return 3;
}

enum { REST = 0x80, END_OF_TRACK = 0xFF };

static void begin_note(int t, u8 note, int heard) {
    if (note & REST && (heard || note == END_OF_TRACK)) {
        if ((u8)(track_flags[t] << 2) == TRIANGLE) {
            set_voice(t, VOLUME, 0);
        } else {
            set_voice(t, VOLUME, 0x10);
            set_voice(t, SWEEP, 0);
            set_voice(t, PITCH, 0);
        }
    }
    if (note & REST || !heard) {
        track_flags[t] &= 0xFF ^ SOUNDS;
    } else {
        u16 pitch = word(PITCHES + note * 2);
        track_pitch[t] = pitch;
        if (!(track_flags[t] & SOUNDS)) {
            set_voice(t, VOLUME, track_volume[t]);
            set_voice(t, SWEEP, track_sweep[t]);
        }
        if (!(track_flags[t] & SLURRED)) set_voice(t, LENGTH, pitch >> 8 | 0x08);
        set_voice(t, PITCH, track_detune[t] + pitch);
        track_flags[t] |= SOUNDS;
    }
    if (track_flags[t] & SLURRED || (envelope_flags[t] & (ENVELOPE | KEEPS_ON)) != ENVELOPE) return;
    envelope_flags[t] &= 0xFF ^ DONE;
    envelope_at[t] = envelope_flags[t] & 0x0F;
    if (envelope_flags[t] & STEADY) sound_level = envelope_level[t] = track_volume[t];
    set_level(t, heard);
}

static void run_track(int t) {
    static u8 *const loops[2] = {&ram[0x736], &ram[0x73F]};
    if (!track_high[t]) return;
    u8 *owner = &voice_owner[track_flags[t] & VOICE];
    int heard = *owner & 0x80;
    if (heard) {
        *owner = t;
        run_vibrato(t);
        run_envelope(t);
    }
    if (--track_wait[t]) return;
    u16 at = track_low[t] | track_high[t] << 8;
    for (;;) {
        u8 c = rd(at++), second = c & 1;
        switch (c >> 4) {
        case 0xA:
            track_flags[t] &= 0xFF ^ SOUNDS;
            if (second) track_sweep[t] = rd(at++);
            else track_volume[t] = rd(at++);
            break;
        case 0xB: {
            u8 *count = &loops[second][t];
            if (!*count) *count = rd(at);
            else if (!--*count) { at += 3; break; }
            at = word(at + 1);
            break;
        }
        case 0xC:
            if (c == 0xC2) at += set_envelope(t, at);
            else if (c == 0xC3) sound_cue++;
            else if (second) track_flags[t] |= SLURRED;
            else track_flags[t] &= 0xFF ^ SLURRED;
            break;
        case 0xD:
            if (second) {
                track_detune[t] = rd(at++);
            } else {
                u8 depth = rd(at++) & 0x1F;
                vibrato[t] = depth ? depth | VIBRATO : 0;
                vibrato_period[t] = rd(at++);
                vibrato_wait[t] = vibrato_offset[t] = 0;
            }
            break;
        case 0xE:
            if (second) {
                u8 *top = &ram[0x100 + (track_stack[t] -= 3)];
                at = (top[0] | top[1] << 8) + top[2] + 2;
            } else {
                u8 *top = &ram[0x100 + track_stack[t]];
                top[0] = at;
                top[1] = at >> 8;
                top[2] = 0;
                track_stack[t] += 3;
                at = word(at);
            }
            break;
        case 0xF:
            track_high[t] = 0;
            begin_note(t, END_OF_TRACK, heard);
            return;
        default:
            track_wait[t] = rd(at++);
            track_low[t] = at;
            track_high[t] = at >> 8;
            begin_note(t, c, heard);
            return;
        }
    }
}

static void run_sound(void) {
    for (int i = 0; i < 4; i++) voice_owner[i] = 0xFF;
    for (int t = TRACKS - 1; t >= 0; t--) run_track(t);
}

/* each frame, from the interrupt */
void sound_frame(void) {
    for (int i = REQUESTS - 1; i >= 0; i--) {
        if (sound_requests[i]) start_song(sound_requests[i]);
        sound_requests[i] = 0;
    }
    run_sound();
}

ENTRY(f_5_BFE5) { silence(); }
ENTRY(f_5_BFE8) { start_song(rA); }
ENTRY(f_5_BFF1) { run_sound(); }
ENTRY(f_7_EC45) { sound_frame(); }
ALSO(f_5_806C, f_5_807F, f_5_82C1, f_5_834E, f_5_834F, f_5_8376)

/* ---- music of an area ---- */
void stop_sound(void) {
    map_bank(SOUND_BANK);
    silence();
    map_bank(object_bank);
}

ENTRY(f_7_EC1C, .keeps = Y) { stop_sound(); }
ALSO(f_7_EC5F, f_7_EC64)

#define AREA_MUSIC 0xCD48
void play_area_music(void) {
    stop_sound();
    play_sound(rd(AREA_MUSIC + (area & 7)));
}

ENTRY(f_7_CD3A) { play_area_music(); }
