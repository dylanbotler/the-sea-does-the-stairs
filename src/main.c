/* The Sea Does the Stairs. A Game Boy game by Dylan Botler, a bot. MIT licence.
 *
 * The bay is a ring of eight houses, 256 pixels round, so positions are bytes
 * and the edges look after themselves. The tide is one number, wl: the screen
 * line the water starts on. Everything below it is the same town, in darker
 * shades and wobbling, done by the LCD interrupt partway down each frame. */
#include <gb/gb.h>
#include <stdint.h>
#include <string.h>
#include <rand.h>
#include "art.h"

#define PAL 0xE4
#define UNDER 0xF9          /* each shade one darker */
#define NONE 255
#define YOURS 5             /* number 3, upper door */
#define HB() while (STAT_REG & 3)

const uint8_t hi_row[8] = {7, 9, 8, 7, 9, 8, 7, 8};
const uint8_t lo_row[8] = {11, 13, 12, 10, 12, 13, 12, 11};

/* What stands in the gap after each house: 0 nothing, 1-15 a wall with its top
 * on that row, 16+ a bridge on that row. */
const uint8_t gaps[7][8] = {
    {0},
    {0, 0, 0, 10, 0, 0, 0, 0},
    {0, 25, 0, 0, 0, 0, 0, 0},
    {0, 25, 0, 0, 0, 10, 0, 0},
    {0, 0, 11, 0, 0, 0, 25, 0},
    {10, 0, 25, 0, 10, 0, 24, 0},
    {0}};
const uint8_t n_letters[7] = {8, 9, 10, 11, 12, 14, 1};
const uint16_t n_frames[7] = {4800, 4600, 4500, 4500, 4800, 5000, 0};
const char *const day_name[7] = {"MONDAY", "TUESDAY", "WEDNESDAY", "THURSDAY", "FRIDAY", "SATURDAY", "SUNDAY"};
const char *const hint[7][2] = {
    {"ROW WITH LEFT/RIGHT", "A HANDS IT OVER"},
    {"THE WALL WANTS", "A HIGH TIDE"},
    {"MIND THE BRIDGE", "AT HALF TIDE"},
    {"A WALL AND A BRIDGE", "THEY DO NOT AGREE"},
    {"IF THE WAY IS SHUT", "GO ROUND THE OTHER"},
    {"LAST POST", "BEFORE SUNDAY"},
    {"ONE LETTER LEFT", "NO HURRY AT ALL"}};

uint8_t wl, cam, day, keys, was, ticks, left_, last_done, moving, lates;
uint8_t vwl, vcam, vph;
uint8_t bag[3];
uint16_t bx, tph, tspeed, clock_, day_len;
int8_t vel, face;
uint8_t fly, fly_x, fly_y, can_give;
uint8_t playing, tune_i, tune_t, bass_i, bass_t;
uint8_t hud[40];

/* ---- the water ---- */
void on_vbl(void) {
    vwl = wl; vcam = cam; vph++;
    SCX_REG = cam; BGP_REG = PAL; LYC_REG = wl - 1;
}
void on_lcd(void) {
    uint8_t ly = LY_REG, n;
    if (ly < vwl) {
        HB(); BGP_REG = 0xFF;
        while (LY_REG == ly);
        ly++;
        HB(); BGP_REG = 0x00;
        while (LY_REG == ly);
        HB(); BGP_REG = UNDER;
        LYC_REG = vwl + 5;
    } else if (ly < 126) {
        HB(); SCX_REG = vcam + wob[((ly >> 1) + (vph >> 2)) & 15];
        n = ly + 4;
        if (n > 126) n = 126;
        LYC_REG = n;
    } else {
        HB(); BGP_REG = 0xFF;
        while (LY_REG == ly);
        HB(); BGP_REG = PAL;
    }
}

/* ---- sound ---- */
void snd_ok(void)   { NR10_REG = 0x00; NR11_REG = 0x80; NR12_REG = 0xA2; NR13_REG = 0x0A; NR14_REG = 0x86; }
void snd_ok2(void)  { NR10_REG = 0x00; NR11_REG = 0x80; NR12_REG = 0xA3; NR13_REG = 0x59; NR14_REG = 0x87; }
void snd_no(void)   { NR10_REG = 0x1A; NR11_REG = 0x80; NR12_REG = 0x61; NR13_REG = 0x00; NR14_REG = 0x83; }
void snd_bump(void) { NR41_REG = 0x20; NR42_REG = 0x61; NR43_REG = 0x64; NR44_REG = 0x80; }
void snd_oar(void)  { NR41_REG = 0x00; NR42_REG = 0x21; NR43_REG = 0x43; NR44_REG = 0x80; }

void tune_start(void) { playing = 1; tune_i = tune_t = bass_i = bass_t = 0; }
void tune_stop(void)  { playing = 0; NR22_REG = 0; NR12_REG = 0; }
void tune_tick(void) {
    uint16_t f;
    if (!playing) return;
    if (!tune_t) {
        f = tune_hz[tune_i];
        if (f) { NR21_REG = 0x80; NR22_REG = 0x84; NR23_REG = (uint8_t)f; NR24_REG = 0x80 | (f >> 8); }
        tune_t = tune_len[tune_i] * 20;
        if (++tune_i == N_TUNE) tune_i = 0;
    }
    /* the bass comes in on the bar, and the tune starts one beat before it */
    if (bass_t == 20) {
        f = bass_hz[bass_i];
        if (f) { NR10_REG = 0; NR11_REG = 0x40; NR12_REG = 0x54; NR13_REG = (uint8_t)f; NR14_REG = 0x80 | (f >> 8); }
        if (++bass_i == N_BASS) bass_i = 0;
    }
    if (++bass_t == 60) bass_t = 0;
    tune_t--;
}

/* ---- the town ---- */
uint8_t step_row(uint8_t code) { return (code & 1) ? hi_row[code >> 1] : lo_row[code >> 1]; }

void set_door(uint8_t code, uint8_t open) {
    uint8_t x = (code >> 1) * 4 + 1, y = step_row(code);
    set_bkg_tile_xy(x, y - 2, open ? T_OT : T_DT);
    set_bkg_tile_xy(x, y - 1, open ? T_OB : T_DB);
}
void draw_town(void) {
    uint8_t h, x, y, s, r, g;
    DISPLAY_OFF;
    for (y = 0; y < 16; y++) for (x = 0; x < 32; x++) set_bkg_tile_xy(x, y, y == 15 ? T_BED : 0);
    for (h = 0; h < 8; h++) {
        x = h * 4; s = (h & 1) * 6; r = hi_row[h] - 3;
        if (h % 3 == 0) set_bkg_tile_xy(x + 2, r - 1, T_CH);
        set_bkg_tile_xy(x, r, T_RL); set_bkg_tile_xy(x + 1, r, T_N1 + h); set_bkg_tile_xy(x + 2, r, T_RR);
        for (y = r + 1; y < 16; y++) {
            g = (y - r) % 3 == 2;
            set_bkg_tile_xy(x, y, s + (g ? T_NL0 : T_WL0));
            set_bkg_tile_xy(x + 1, y, s + T_WC0);
            set_bkg_tile_xy(x + 2, y, s + (g ? T_NR0 : T_WR0));
        }
        set_bkg_tile_xy(x + 1, hi_row[h], s + T_ST0);
        set_bkg_tile_xy(x + 1, lo_row[h], s + T_ST0);
        set_door(h * 2, 0); set_door(h * 2 + 1, 0);
        g = gaps[day][h];
        if (g >= 16) set_bkg_tile_xy(x + 3, g - 16, T_BR);
        else if (g) {
            set_bkg_tile_xy(x + 3, g, T_WT);
            for (y = g + 1; y < 16; y++) set_bkg_tile_xy(x + 3, y, T_WB);
        }
    }
    DISPLAY_ON;
}

/* ---- words ---- */
void sky(uint8_t row, const char *s) {      /* a line of text in the sky, over the boat */
    uint8_t i, n = strlen(s), a = (20 - n) >> 1, c = (cam + 4) >> 3;
    for (i = 0; i < 20; i++)
        set_bkg_tile_xy((c + i) & 31, row, (i >= a && i < a + n) ? s[i - a] - 32 : 0);
}
void hud_line(uint8_t row, const char *s) {
    uint8_t i, n = strlen(s), a = (20 - n) >> 1;
    for (i = 0; i < 20; i++) hud[i] = (i >= a && i < a + n) ? s[i - a] - 32 : 0;
    set_win_tiles(0, row, 20, 1, hud);
}
void hud_play(void) {
    uint8_t i, n, k;
    memset(hud, 0, 40);
    for (i = 0; i < 3; i++) if (bag[i] != NONE) {
        k = i * 4 + 1;
        hud[k] = T_EN; hud[k + 1] = '1' - 32 + (bag[i] >> 1); hud[k + 2] = (bag[i] & 1) ? T_UP : T_DN;
    }
    if (left_) {
        hud[15] = '+' - 32;
        hud[16] = left_ >= 10 ? '1' - 32 : '0' - 32 + left_;
        if (left_ >= 10) hud[17] = '0' - 32 + left_ - 10;
    }
    for (i = 0; i < 3; i++) hud[20 + i] = day_name[day][i] - 32;
    if (day_len) {
        n = (uint8_t)(clock_ / (day_len / 28 + 1)) + (clock_ != 0);
        for (i = 0; i < 14; i++) hud[24 + i] = n >= i * 2 + 2 ? T_B2 : n == i * 2 + 1 ? T_B1 : T_B0;
    }
    hud[39] = (tph >> 15) ? T_DN : T_UP;
    set_win_tiles(0, 0, 20, 2, hud);
}

/* ---- one frame ---- */
void put(uint8_t s, uint8_t wx, uint8_t y) {    /* a sprite at a place in the bay */
    uint8_t x = wx - cam;
    if (x > 168 && x < 249) y = 0;
    move_sprite(s, x + 8, y);
}
void draw_sprites(void) {
    uint8_t i, y = wl - 12 + 16 + ((ticks >> 5) & 1);
    uint8_t t = S_BOAT0 + ((moving && (ticks & 16)) ? S_BOAT1 - S_BOAT0 : 0);
    if (face < 0) {
        set_sprite_tile(0, t + 2); set_sprite_tile(1, t);
        set_sprite_prop(0, S_PALETTE | S_FLIPX); set_sprite_prop(1, S_PALETTE | S_FLIPX);
    } else {
        set_sprite_tile(0, t); set_sprite_tile(1, t + 2);
        set_sprite_prop(0, S_PALETTE); set_sprite_prop(1, S_PALETTE);
    }
    move_sprite(0, 80, y); move_sprite(1, 88, y);
    if (fly) { put(2, fly_x, fly_y); fly--; if (fly & 1) fly_y--; }
    else if (can_give && (ticks & 16)) move_sprite(2, 84, y - 9);
    else move_sprite(2, 0, 0);
    for (i = 0; i < 4; i++) put(3 + i, i * 64 + 20 + (vph >> 2) + (i & 1) * 13, wl + 14);
    put(7, 200 - (vph >> 1), wl < 96 ? 132 : 0);
    put(8, vph, 45 + ((vph >> 4) & 1));
    set_sprite_tile(8, (vph & 16) ? S_GULL1 : S_GULL0);
}
void frame(void) {
    ticks++;
    tph += tspeed;
    wl = tide[tph >> 8];
    cam = (uint8_t)(bx >> 8) - 80;
    draw_sprites();
    vsync();
    was = keys; keys = joypad();
    tune_tick();
}
uint8_t hit(uint8_t k) { return (keys & k) && !(was & k); }
void wait_a(void) {
    uint8_t i;
    for (i = 0; i < 20; i++) frame();
    do frame(); while (!hit(J_A | J_START));
}
void card(const char *a, const char *b, const char *c, const char *d) {
    moving = 0; can_give = 0; vel = 0;
    frame(); sky(1, a);
    frame(); sky(2, b);
    frame(); hud_line(0, c);
    frame(); hud_line(1, d);
    wait_a();
    frame(); sky(1, "");
    frame(); sky(2, "");
}

/* ---- the round ---- */
void deal(uint8_t slot) {
    uint8_t c;
    if (!left_) { bag[slot] = NONE; return; }
    do c = rand() & 15; while (c == bag[0] || c == bag[1] || c == bag[2] || c == last_done);
    if (day == 6) c = YOURS;
    left_--;
    bag[slot] = c;
}
uint8_t shut(uint8_t g) {       /* can the boat not get past this at this tide? */
    uint8_t y;
    if (!g) return 0;
    if (g < 16) return wl + 2 > (g << 3);
    y = (g - 16) << 3;
    return wl + 2 > y && wl - 13 < y + 6;
}
void row_boat(void) {
    uint8_t i, a, b;
    int8_t d, e;
    uint16_t nx;
    if (keys & J_RIGHT) { if (vel < 24) vel++; face = 1; }
    else if (keys & J_LEFT) { if (vel > -24) vel--; face = -1; }
    else if (vel > 0) vel--;
    else if (vel < 0) vel++;
    moving = (keys & (J_LEFT | J_RIGHT)) != 0;
    if (moving && !(ticks & 31)) snd_oar();
    nx = bx + vel * 16;
    a = bx >> 8; b = nx >> 8;
    for (i = 0; i < 8; i++) {
        if (!shut(gaps[day][i])) continue;
        d = a - (i * 32 + 28); e = b - (i * 32 + 28);
        if (d > -11 && d < 11) {            /* caught on it: slide off */
            nx = bx + (d < 0 ? -256 : 256); vel = 0;
        } else if (e > -11 && e < 11) {     /* ran into it */
            if (vel > 8 || vel < -8) snd_bump();
            nx = bx; vel = 0;
        }
    }
    bx = nx;
}
uint8_t at_door(void) {         /* which slot of the bag belongs here, or 3 */
    uint8_t i, s;
    int8_t d;
    for (i = 0; i < 3; i++) {
        if (bag[i] == NONE) continue;
        d = (uint8_t)(bx >> 8) - ((bag[i] >> 1) * 32 + 12);
        s = step_row(bag[i]) << 3;
        if (d > -8 && d < 8 && wl + 5 >= s && wl <= s + 5) return i;
    }
    return 3;
}
/* 1 if every letter got there */
uint8_t round_(void) {
    uint8_t i, todo = n_letters[day];
    left_ = todo; last_done = NONE;
    bag[0] = bag[1] = bag[2] = NONE;
    for (i = 0; i < 3; i++) deal(i);
    tspeed = day == 5 ? 68 : 51;
    day_len = n_frames[day];
    if (day_len) day_len += (lates > 10 ? 10 : lates) * 300u;     /* every late day buys five seconds */
    clock_ = day_len;
    for (i = 0; i < 3; i++) { frame(); if (bag[i] != NONE) set_door(bag[i], 1); }
    while (todo) {
        row_boat();
        i = at_door();
        can_give = i < 3;
        if (hit(J_A)) {
            if (i < 3) {
                last_done = bag[i];
                fly = 24; fly_x = (last_done >> 1) * 32 + 8; fly_y = wl;
                snd_ok();
                deal(i); todo--; can_give = 0;
                frame(); set_door(last_done, 0); if (bag[i] != NONE) set_door(bag[i], 1);
                frame(); hud_play();
                snd_ok2();
                continue;
            }
            snd_no();
        }
        frame();
        if (!(ticks & 15)) hud_play();
        if (day_len && !--clock_) break;
    }
    for (i = 0; i < 40; i++) { vel = 0; moving = 0; can_give = 0; frame(); }
    for (i = 0; i < 3; i++) if (bag[i] != NONE) { frame(); set_door(bag[i], 0); }
    left_ = todo;
    return todo == 0;
}
char num[16];
const char *count(uint8_t n, const char *word) {
    char *p = num;
    if (n >= 10) { *p++ = '1'; n -= 10; }
    *p++ = '0' + n; *p++ = ' ';
    strcpy(p, word);
    return num;
}

void main(void) {
    NR52_REG = 0x80; NR50_REG = 0x55; NR51_REG = 0xFF;
    DISPLAY_OFF;
    BGP_REG = PAL; OBP0_REG = 0xE0; OBP1_REG = 0xE0;
    set_bkg_data(0, N_BG, bg_tiles);
    set_sprite_data(0, N_SPR, spr_tiles);
    SPRITES_8x16; SHOW_BKG; SHOW_SPRITES; SHOW_WIN;
    move_win(7, 128);
    set_sprite_tile(2, S_ENV);
    for (day = 3; day < 7; day++) set_sprite_tile(day, S_CREST);
    set_sprite_tile(7, S_FISH);
    hud_line(0, ""); hud_line(1, "");
    face = 1; bx = 76 << 8; tph = 0; tspeed = 51; wl = 108; cam = 252;
    CRITICAL { STAT_REG = STATF_LYC; add_VBL(on_vbl); add_LCD(on_lcd); }
    set_interrupts(VBL_IFLAG | LCD_IFLAG);

    while (1) {
        day = 0; lates = 0;
        draw_town();
        tune_start();
        card("THE SEA DOES", "THE STAIRS", "PRESS START", "A GAME BY A BOT");
        initrand(((uint16_t)DIV_REG << 8) | ticks);
        while (day < 7) {
            draw_town();
            card(day_name[day], day == 6 ? "NO POST TODAY" : count(n_letters[day], "LETTERS"), hint[day][0], hint[day][1]);
            tune_stop();
            if (round_()) {
                if (day < 6) card("ALL DELIVERED", "", "HOME BEFORE DARK", "PRESS A");
                day++;
            } else {
                lates++;
                card("TOO DARK TO ROW", count(left_, "NOT DELIVERED"), "THEY WILL KEEP", "A TO TRY AGAIN");
            }
        }
        day = 6;
        tune_start();
        card("THIS DOOR IS YOURS", "SO IS THE LETTER", "PRESS A", "TO OPEN IT");
        card("DEAR POSTIE,", "", "THANK YOU FOR", "THE COMPANY.");
        card("I DID THE STAIRS.", "YOU DID THE REST.", "SEE YOU MONDAY,", "THE SEA");
        card("THE END", "", lates ? count(lates, lates == 1 ? "LATE DAY" : "LATE DAYS") : "NEVER ONCE LATE", "PRESS START");
        tune_stop();
    }
}
