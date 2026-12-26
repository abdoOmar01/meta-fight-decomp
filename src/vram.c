/* Video memory can only be written between two pictures. The game collects
 * commands in vram_queue, and the frame interrupt runs them. A command is
 *
 *   address (2 bytes), kind | number of bytes, bytes */
#include "game.h"
#include "funcs.h"

/* ---- places ---- */
/* The name tables are 64 x 30 tiles; name_x, name_y is a tile. */
void locate_name(void) {
    vram_address = 0x2000 | (name_x & 0x20) << 5 | name_y << 5 | (name_x & 0x1F);
}

ENTRY(f_7_F0E9, .keeps = X | Y) { locate_name(); }

/* the attribute byte for this tile */
void locate_attribute(void) {
    vram_address = 0x23C0 | (name_x & 0x20) << 5 | (name_y << 1 & 0x38) | (name_x >> 2 & 7);
}

ENTRY(f_7_F111, .keeps = X | Y) { locate_attribute(); }

#define ROWS 30
u8 wrap_row(u8 row, int negative) {
    if (negative) return row + ROWS;
    return row >= ROWS ? row - ROWS : row;
}

ENTRY(f_7_F0A0, .keeps = A | X | Y) { rA = wrap_row(rA, fN); }

/* name_x, name_y = tile of the current object */
static u8 half_blocks(u16 at) { return at >> 7; }

void locate_object(void) {
    name_x = half_blocks(self.x) - half_blocks(drawn_x) + name_camera_x;
    u8 row = half_blocks(self.y) - half_blocks(drawn_y + 0x40) + name_camera_y;
    name_y = wrap_row(row, row >> 7);
}

ENTRY(f_7_F0AE, .keeps = X | Y) { locate_object(); }

/* ---- writing the queue ---- */
void queue_begin(u8 kind) {
    u8 at = queue_size;
    vram_queue[at] = vram_address & 0xFF;
    vram_queue[(u8)(at + 1)] = vram_address >> 8;
    queue_head = at + 2;
    vram_queue[queue_head] = kind;
    queue_size = at + 3;
}

ENTRY(f_7_FA69, .keeps = X | Y) { queue_begin(QUEUE_ROW); rX = queue_size; }
ENTRY(f_7_FA6D, .keeps = X | Y) { queue_begin(QUEUE_COLUMN); rX = queue_size; }
ENTRY(f_7_FA71, .keeps = X | Y) { queue_begin(QUEUE_ATTRIBUTES); rX = queue_size; }
ENTRY(f_7_FA73, .keeps = X | Y) { queue_begin(rA); rX = queue_size; }

void queue_byte(u8 value) { vram_queue[queue_size++] = value; }

ENTRY(f_7_FA60, .keeps = X | Y) { queue_byte(rA); rX = queue_size; }

void queue_end(void) { vram_queue[queue_head] |= (u8)(queue_size - queue_head - 1); }

ENTRY(f_7_FA8A, .keeps = X | Y) { queue_end(); rX = queue_head; }

/* ---- running it ---- */
void run_vram_queue(void) {
    u8 at = 0;
    while (at < queue_size) {
        u8 low = queue_address[0] = vram_queue[at++], high = queue_address[1] = vram_queue[at++];
        rd(PPUSTATUS);
        wr(PPUADDR, high);
        wr(PPUADDR, low);
        u8 kind = vram_queue[at++], n = kind & 0x3F;
        if (kind & QUEUE_COLUMN || !(kind & QUEUE_ATTRIBUTES)) {
            wr(PPUCTRL, kind & QUEUE_COLUMN ? CTRL_COLUMNS : 0);
            do wr(PPUDATA, vram_queue[at++]); while (--n);
        } else {                /* a column of attributes: every 8th byte */
            do {
                rd(PPUSTATUS);
                wr(PPUADDR, high);
                wr(PPUADDR, queue_address[0]);
                queue_address[0] += 8;
                wr(PPUDATA, vram_queue[at++]);
            } while (--n);
        }
        rY = 0;
    }
    queue_size = 0;
    wr(PPUCTRL, ppuctrl);
}

ENTRY(f_7_FA98, .keeps = Y) { run_vram_queue(); }

/* ---- drawing ---- */
/* Tiles at name_x, name_y, column by column. source: columns << 4 | rows, then
 * all tiles; with b7 only the first one, and the others lie as in the 16 x 16
 * table of tiles, turned around. */
void draw_tiles(void) {
    hook_tiles_drawn();
    u8 top = name_y, head = rd(source), columns = head >> 4 & 7, rows = head & 15, at = 1;
    int numbered = head & 0x80;
    if (numbered) tile = rd(source + at++);
    for (;;) {
        locate_name();
        queue_begin(QUEUE_COLUMN);
        u8 number = tile, left = rows;
        for (;;) {
            queue_byte(numbered ? number++ : rd(source + at++));
            if (!--left) break;
            if (++name_y == ROWS) {
                name_y = 0;
                queue_end();
                locate_name();
                queue_begin(QUEUE_COLUMN);
            }
        }
        queue_end();
        tile += 0x10;
        if (!--columns) break;
        name_y = top;
        name_x++;
    }
    rX = queue_head;
    rY = at;
}

/* callers checked: they do not use the temporaries */
ENTRY(f_7_F133, .keeps = X | Y, .scratch = {0x01, 0x02, 0x03}) {
    draw_tiles();
    ram[0] = rd(source) & 0x8F;
}

/* Text at source + from that ends with 0 -> what comes behind it. */
u8 write_text(u8 from) {
    locate_name();
    queue_begin(QUEUE_ROW);
    for (u8 c; (c = rd(source + from++)); name_x++) queue_byte(c);
    queue_end();
    return from;
}

ENTRY(f_7_F1A7, .keeps = Y) { rY = write_text(rY); }

#define DIGITS 0xF6             /* tile of the 0 */
void write_number(u8 number) {
    u8 n = to_bcd(number);
    locate_name();
    queue_begin(QUEUE_ROW);
    queue_byte((n >> 4) + DIGITS);
    queue_byte((n & 15) + DIGITS);
    queue_end();
}

ENTRY(f_7_F1BF, .keeps = Y, .scratch = {0x100, 0x01}) { write_number(rA); }
ALSO(f_7_F1D9)

void write_digit(u8 n) {
    locate_name();
    queue_begin(QUEUE_ROW);
    queue_byte(n + '0');
    queue_end();
}

ENTRY(f_7_F1E1, .keeps = Y) { write_digit(rA); }

/* ---- without the queue, while the screen is off ---- */
/* packed: 0 = end, 1-$7F: so many times the next byte, else b0-6 = number of
 * bytes that follow (0 = 128) */
void unpack_picture(void) {
    u16 at = source;
    disable_nmi();
    hide_screen();
    ppuctrl &= ~CTRL_COLUMNS;
    wr(PPUCTRL, ppuctrl);
    for (u8 n; (n = rd(at++)); ) {
        if (n & 0x80) {
            do wr(PPUDATA, ram[0] = rd(at++)); while (--n & 0x7F);
        } else {
            u8 value = rd(at++);
            while (n--) wr(PPUDATA, value);
        }
    }
    ram[0] = 0;
    rY = at - source;
    source += (at - source) & 0xFF00;
    enable_nmi();
}

ENTRY(f_7_F2D4, .keeps = Y) { unpack_picture(); }
ALSO(f_7_F2F5, f_7_F307, f_7_F317, f_7_F323)

/* both name tables empty, all colours black */
void empty_screen(void) {
    black_palette();
    hide_screen();
    scroll_x = scroll_page = scroll_y = 0;
    ppuctrl = (ppuctrl & 0xD0) | 0x90;
    wr(PPUCTRL, ppuctrl);
    rd(PPUSTATUS);
    wr(PPUADDR, 0x20);
    wr(PPUADDR, 0x00);
    for (int i = 0; i < 0x800; i++) wr(PPUDATA, 0);
}

ENTRY(f_7_F327, .keeps = Y) { empty_screen(); rY = 0; }
