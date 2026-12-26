#include <string.h>
#include "wide.h"
int wide_width = NES_W;
uint32_t wide_fb[WIDE_MAX * NES_H];
int wide_in_room, wide_no_sprites;
FILE *wide_sprite_log;
long wide_checked, wide_mismatched, wide_frames, wide_late;
void wide_oam_dma(uint8_t page) { (void)page; }
void wide_nmi_done(void) {}
void wide_compose(int check) {
    (void)check;
    memset(wide_fb, 0, sizeof wide_fb);
    for (int y = 0; y < NES_H; y++) memcpy(wide_fb + y * wide_width + (wide_width - NES_W) / 2, framebuffer + y * NES_W, NES_W * 4);
}
size_t wide_state(uint8_t *buf, int save) { (void)buf; (void)save; return 0; }
size_t wide_trial_state(uint8_t *buf, int save) { (void)buf; (void)save; return 0; }
