// SPDX-License-Identifier: MIT
// Game layer of UndisputedNX. The runtime inherited from tkdr-nx calls a few title hooks (second
// pad, Tekken 5 stage/character renderers). UFC Undisputed 2010 has none of those yet: these are
// their neutral versions, so the generic runtime behaves exactly as for an unmodified game.
#include <stddef.h>
#include <stdint.h>
#include "p2.h"
#include "t5char.h"
#include "t5stage.h"
#include "t5mob.h"

uint32_t g_buttons2;
uint8_t g_analog2_x = 128, g_analog2_y = 128;
int g_p2_pad_connected = -1;
int g_p2_active = 0;
int g_pad_kind[2] = {-1, -1};

void p2_init(void) {}
int p2_active(void) { return 0; }
int p2_mode(void) { return -1; }
const char *p2_overlay_text(void) { return NULL; }

uint32_t controls_frame_begin(void) { return 0; }
void controls_frame_end(uint32_t raw, uint32_t written) { (void)raw; (void)written; }
uint32_t controls_p2_buttons(uint32_t raw) { return raw; }
void controls_tables(uint32_t p1side, int p2_on) { (void)p1side; (void)p2_on; }
uint32_t controls_word_bits(int player) { (void)player; return 0; }
void controls_init(uint32_t (*alloc)(uint32_t size)) { (void)alloc; }
void controls_set_editor(int player) { (void)player; }
uint32_t controls_dirs(uint32_t word) { return word; }
int controls_screen(void) { return 0; }
uint32_t controls_draw_format(uint32_t ra, uint32_t item) { (void)ra; (void)item; return 0; }
void controls_draw_extra(const struct Ctx *call) { (void)call; }
void controls_hold_prompt(struct Ctx *call) { (void)call; }
void extras_frame(void) {}
void jinpachi_trace_frame(void) {}
void extras_select_frame(void) {}
void extras_select_after(uint32_t cur) { (void)cur; }
void stagebgm_frame(void) {}

void t5char_gl_init(int gles, int earlyz) { (void)gles; (void)earlyz; }
int t5char_available(void) { return 0; }
void t5char_set_side(int side, int on) { (void)side; (void)on; }
int t5char_side_on(int side) { (void)side; return 0; }
void t5char_submit_skel(int side, const float *m, const uint8_t *v, int n) { (void)side; (void)m; (void)v; (void)n; }
int t5char_take_pending(int side, float b[T5CHAR_BODY_BONES * 12], int *hb, float h[T5CHAR_HEAD_BONES * 12], int *hh) {
    (void)side; (void)b; (void)h; *hb = 0; *hh = 0; return 0;
}
void t5char_gl_render(const float vp[16], const float zmap[2], const float *bm, int hb, const float *hm, int hh,
                      uint32_t zfunc) { (void)vp; (void)zmap; (void)bm; (void)hb; (void)hm; (void)hh; (void)zfunc; }

int t5stage_has_stage(int id) { (void)id; return 0; }
void t5stage_set_active(int id) { (void)id; }
int t5stage_active(void) { return -1; }
int t5stage_eye_from_vp(const float vp[16], float eye[3]) { (void)vp; (void)eye; return 0; }
void t5stage_gl_init(int gles, int earlyz) { (void)gles; (void)earlyz; }
void t5stage_gl_preload(void) {}
void t5stage_gl_render(int id, const float vp[16], const float zmap[2], const float o[3], const float f[2],
                       const float d[3], uint32_t z) { (void)id; (void)vp; (void)zmap; (void)o; (void)f; (void)d; (void)z; }

void t5mob_gl_init(int gles, int earlyz) { (void)gles; (void)earlyz; }
int t5mob_load(int id, const char *p) { (void)id; (void)p; return 0; }
int t5mob_load_mem(int id, uint8_t *b, size_t n, const char *l) { (void)id; (void)b; (void)n; (void)l; return 0; }
void t5mob_unload(void) {}
void t5mob_draw(const float vp[16], const float zmap[2], const float s[3], const float o[3], const GLuint *t,
                uint32_t n, GLuint w, double ts, const float eye[3], const float f[2]) {
    (void)vp; (void)zmap; (void)s; (void)o; (void)t; (void)n; (void)w; (void)ts; (void)eye; (void)f;
}

uint32_t t5stage_frames(void) { return 0; }

// $gp from the EBOOT's sceModuleInfo (UFC Undisputed 2010, ULES01410).
uint32_t game_module_gp(void) { return 0x08C31584u; }

// Extra state printed when a TRAP stops the game: the Ad-hoc matching manager (gp-0x7F44) and its peer list.
#include <stdio.h>
#include "recomp.h"
void game_trap_dump(Ctx *c) {
    uint32_t m = mem_r32(0x08C31584u - 0x7F44u);
    fprintf(stderr, "  matching mgr=%08X", m);
    if (m >= 0x08800000u && m < 0x09FFF000u)
        for (uint32_t o = 0x430; o < 0x480; o += 4) fprintf(stderr, "%s%03X:%08X", o % 16 ? " " : "\n   ", o, mem_r32(m + o));
    uint32_t sp = c->r[29];
    fprintf(stderr, "\n  sp+34=%08X sp+38=%08X sp+3C=%08X\n", mem_r32(sp + 0x34), mem_r32(sp + 0x38), mem_r32(sp + 0x3C));
}
