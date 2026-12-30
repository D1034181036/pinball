// GBA front end: mode 4 background, sprites for the moving parts, palette writes for the lamps.
#include "assets.h"
#include "game.h"
#include "scores.h"
#include "sound.h"

#define REG16(a) (*(volatile u16 *)(a))
#define DISPCNT REG16(0x04000000)
#define VCOUNT REG16(0x04000006)
#define KEYINPUT REG16(0x04000130)
#define TM2CNT_L REG16(0x04000108)
#define TM2CNT_H REG16(0x0400010a)
#define BLDCNT REG16(0x04000050)
#define BLDY REG16(0x04000054)
#define DMA3SAD (*(volatile u32 *)0x040000d4)
#define DMA3DAD (*(volatile u32 *)0x040000d8)
#define DMA3CNT (*(volatile u32 *)0x040000dc)
#define BG_PAL ((volatile u16 *)0x05000000)
#define OBJ_PAL ((volatile u16 *)0x05000200)
#define VRAM ((volatile u16 *)0x06000000)
#define OBJ_VRAM ((volatile u32 *)0x06014000)       // bitmap modes only have the upper half
#define OAM ((volatile u16 *)0x07000000)

enum { K_A = 1, K_B = 2, K_SELECT = 4, K_START = 8, K_RIGHT = 16, K_LEFT = 32, K_UP = 64, K_DOWN = 128, K_R = 256, K_L = 512 };

// Load counters for tests in an emulator. Units of 64 CPU cycles; a frame is 4389. dbg_worst leaves out screen changes.
volatile u32 dbg_worst, dbg_worst_change, dbg_frames, dbg_missed;

// Runs from internal RAM as 32 bit code, several times faster than from the cartridge.
#define FAST __attribute__((section(".iwram"), target("arm"), noinline))

enum { S_TITLE, S_DEMO, S_READY, S_PLAY, S_MENU, S_ENTRY, S_TABLE };
volatile int state;                                 // volatile: read by emulator tests
static int state_t;

// Flippers as in Kirby's Pinball Land (Left or Down, and A), plus the shoulder buttons and B. Holding any of them
// pulls the plunger while the ball waits in the lane.
enum { KEYS_LEFT = K_LEFT | K_DOWN | K_L, KEYS_RIGHT = K_A | K_B | K_R };

void game_event(int ev) {
  if (state != S_PLAY && state != S_DEMO) return;
  switch (ev) {
    case EV_FLIP: sound_play(SFX_FLIP); break;
    case 'A': case 'B': case 'C': sound_play(SFX_BUMP0 + ev - 'A'); break;
    case 'S': case 'T': sound_play(SFX_SLING); break;
    case 'R': case EV_POST: sound_play(SFX_POST); break;
    case EV_LANE: sound_play(SFX_LANE); break;
    case EV_LANES: sound_play(SFX_LANES); break;
    case 'H': sound_play(SFX_HOLE); break;
    case EV_KICK: sound_play(SFX_KICK); break;
    case EV_LAUNCH: sound_play(SFX_LAUNCH); break;
    case 'D': sound_play(SFX_DRAIN); break;
    case EV_MISSION: sound_play(SFX_MISSION); break;
    case EV_RECORD: sound_play(SFX_RECORD); break;
    case EV_OVER: sound_play(SFX_OVER); break;
  }
}

// ---------------------------------------------------------------- text
typedef struct { u8 x, y, big, color; char old[17]; } Label;
enum { T_SCORE, T_HIGH, T_MSG, T_PTS, T_HEAD, T_COUNT };
static Label labels[T_COUNT] = {
  { PANEL_X, 42, 1, I_TEXT, "" }, { PANEL_X, 82, 0, I_GOLD, "" }, { PANEL_X, 124, 0, I_TEXT, "" },
  { PANEL_X + 72, 124, 0, I_GOLD, "" }, { PANEL_X, 30, 0, I_DIM, "" },
};

FAST static void draw_char(int x, int y, int ch, int big, int color) {
  const u8 *gl = font[ch - 32];
  int s = big ? 2 : 1;
  for (int r = 0; r < 11 * s; r++) {
    int bits = gl[big ? r >> 1 : r];
    volatile u16 *p = VRAM + ((y + r) * 240 + x) / 2;   // x is always even
    for (int c = 0; c < 6 * s; c += 2) {
      int a = bits >> (big ? c >> 1 : c) & 1, b = bits >> (big ? c >> 1 : c + 1) & 1;
      *p++ = (a ? color : I_PANEL) | (b ? color : I_PANEL) << 8;
    }
  }
}

static void draw_text(int x, int y, const char *s, int big, int color) {
  for (; *s; s++, x += big ? 12 : 6) draw_char(x, y, *s, big, color);
}

// Redraws only the characters that changed.
static void set_label(int id, const char *s) {
  Label *l = &labels[id];
  int ended = 0, old_ended = 0;
  for (int i = 0; i < 16; i++) {
    if (!s[i]) ended = 1;
    if (!l->old[i]) old_ended = 1;
    if (ended && old_ended) break;
    char now = ended ? ' ' : s[i], was = old_ended ? ' ' : l->old[i];
    if (now != was) draw_char(l->x + i * (l->big ? 12 : 6), l->y, now, l->big, l->color);
    l->old[i] = ended ? 0 : now;
    if (!ended) l->old[i + 1] = old_ended ? 0 : l->old[i + 1];
  }
}

static const char *number(char *end, u32 n, const char *prefix) {
  *--end = 0;
  do { *--end = '0' + n % 10; n /= 10; } while (n);
  if (*prefix) *--end = *prefix;
  return end;
}

// ---------------------------------------------------------------- lamps
static u8 lamp_state[LAMPS];
static void lamp(int id, int on) {
  if (lamp_state[id] == on) return;
  lamp_state[id] = on;
  for (int i = 0; i < LEVELS; i++) BG_PAL[16 + id * LEVELS + i] = lamp_ramps[id][on][i];
}

// ---------------------------------------------------------------- sprites
static void sprite(int i, int a0, int a1, int a2) { OAM[i * 4] = a0; OAM[i * 4 + 1] = a1; OAM[i * 4 + 2] = a2; }
static void hide(int i) { OAM[i * 4] = 0x200; }

static void draw_sprites(void) {
  if (g.over_t > 0 || g.drain_t > 0 || state == S_MENU) hide(0);
  else {
    // Tiles are centred on (4, 4) within the 8 x 8 cell, in quarter pixel steps.
    s32 x = (s32)(((s64)g.ball.x * SCALE_Q16) >> 16) - (7 << 15);
    s32 y = (s32)(((s64)(g.ball.y - (VIEW_TOP << 16)) * SCALE_Q16) >> 16) - (7 << 15);
    int fx = (x & 0xffff) * SUBPIX >> 16, fy = (y & 0xffff) * SUBPIX >> 16;
    int sx = x >> 16, sy = y >> 16;
    if (sy >= 160 || sy <= -8) hide(0);
    else sprite(0, sy & 255, sx & 511, (g.saucer_hold > 0 ? TILE_BALL_SMALL : TILE_BALL) + fy * SUBPIX + fx);
  }
  for (int i = 0; i < 2; i++) {
    int fr = (int)(((s64)(g.flip[i].ang + Q24(0.45)) * (FLIP_FRAMES - 1) + Q24(0.45)) / Q24(0.9));
    sprite(1 + i, FLIP_SY, (i ? FLIP_RX | 1 << 12 : FLIP_LX) | 2 << 14, (TILE_FLIP + fr * 16) | 1 << 12);
  }
  int pf = (g.pull * (PLUNGE_FRAMES - 1) + 0x8000) >> 16;
  sprite(3, PLUNGE_SY | 2 << 14, PLUNGE_SX, (TILE_PLUNGE + pf * 2) | 2 << 12);
}

// Big text over the table, as sprites: up to two lines of BANNER_COLS characters.
enum { BANNER_COLS = 6, BANNER_MAX = 2 * BANNER_COLS, BANNER_OAM = 4, BANNER_TILE = 512 - BANNER_MAX * 8 };
static struct { const char *text; int t; } banner;  // t: frames left, -1 until replaced

FAST static void banner_glyph(int slot, const u8 *gl) {
  volatile u32 *to = OBJ_VRAM + (BANNER_TILE + slot * 8) * 8;
  u32 row[34];
  for (int y = 0; y < 34; y++) row[y] = 0;
  for (int y = 0; y < 22; y++)                      // doubled, one pixel in from the edge for the outline
    for (int x = 0; x < 6; x++) if (gl[y >> 1] >> x & 1) row[y + 2] |= 6u << (x * 2);
  for (int y = 0; y < 32; y++) {
    u32 m = row[y + 1], a = m | row[y] | row[y + 2], edge = (a | a << 1 | a >> 1) & ~m;
    for (int half = 0; half < 2; half++) {
      u32 v = 0;
      for (int x = 0; x < 8; x++) {
        int bit = half * 8 + x;
        v |= (u32)((m >> bit & 1) * 2 + (edge >> bit & 1)) << (x * 4);
      }
      to[((y >> 3) * 2 + half) * 8 + (y & 7)] = v;
    }
  }
}

static void show_banner(const char *text, int frames, u16 color) {
  banner.t = frames;
  if (banner.text == text) return;
  banner.text = text;
  OBJ_PAL[49] = 0;
  OBJ_PAL[50] = color;
  int cols = 0, lines = 1, n = 0, line = 0, col = 0;
  for (const char *p = text; *p; p++) {
    if (*p == '\n') { lines++; col = 0; }
    else if (++col > cols) cols = col;
  }
  col = 0;
  for (const char *p = text; *p && n < BANNER_MAX; p++) {
    if (*p == '\n') { line++; col = 0; continue; }
    banner_glyph(n, font[*p - 32]);
    int x = 56 - cols * 13 / 2 + col * 13, y = lines > 1 ? 73 + line * 23 : 76;
    sprite(BANNER_OAM + n, y | 2 << 14, x | 2 << 14, (BANNER_TILE + 512 + n * 8) | 3 << 12);
    n++; col++;
  }
  for (; n < BANNER_MAX; n++) hide(BANNER_OAM + n);
}

static void hide_banner(void) {
  banner.text = 0;
  for (int i = 0; i < BANNER_MAX; i++) hide(BANNER_OAM + i);
}

static void draw_lamps(void) {
  if (state == S_READY) {                           // light show before the first ball
    static const u8 order[] = { L_SLING0, L_SAUCER, L_REBOUND, L_LANE0, L_BUMP0, L_LANE1, L_BUMP1, L_LANE2, L_BUMP2, L_SLING1 };
    for (unsigned i = 0; i < sizeof order; i++)
      lamp(order[i], state_t < 64 ? (state_t / 3 + 20 - (int)i) % 10 < 3 : state_t & 4 ? 1 : 0);
    for (int i = 0; i < 3; i++) lamp(L_BALL0 + i, state_t > 16 + i * 12);
    return;
  }
  int flash = g.lanes_flash / 6 % 2 == 0;
  for (int i = 0; i < 3; i++) {
    lamp(L_LANE0 + i, g.lanes_flash > 0 ? !flash : g.lane[i]);
    lamp(L_BUMP0 + i, g.bump_hit[i] > 0);
    lamp(L_BALL0 + i, i < g.balls);
  }
  for (int i = 0; i < 2; i++) {
    lamp(L_SLING0 + i, g.sling_hit[i] > 0);
    lamp(L_MISSION0 + i, g.mission[i]);
  }
  lamp(L_REBOUND, g.rebound_hit > 0);
  lamp(L_GATE, g.gate_hit > 0);
  lamp(L_SAUCER, g.saucer_hold > 0 && g.saucer_hold / 6 % 2 == 0);
}

// ---------------------------------------------------------------- side panel
enum { P_NONE, P_GAME, P_TABLE, P_ENTRY };
static int panel, table_row, my_rank = -1;
static struct { char name[NAME_LEN + 1]; int pos, repeat; } entry;

FAST static void fill(int x, int y, int w, int h, int color) {       // x and w even
  for (int r = 0; r < h; r++) {
    volatile u16 *p = VRAM + ((y + r) * 240 + x) / 2;
    for (int c = 0; c < w; c += 2) *p++ = color | color << 8;
  }
}

static void open_panel(int p) {
  if (panel == p) return;
  panel = p;
  for (int y = 28; y < 160; y++) {                  // the background holds the ball counter
    DMA3SAD = (u32)&bg_bitmap[(y * 240 + 118) / 2];
    DMA3DAD = (u32)&VRAM[(y * 240 + 118) / 2];
    DMA3CNT = 61 | 1u << 31;
  }
  for (int i = 0; i < T_COUNT; i++) labels[i].old[0] = 0;
  if (p != P_GAME) fill(PANEL_X, 108, 40, 10, I_PANEL);
  if (p == P_GAME) {
    draw_text(PANEL_X, 31, "SCORE", 0, I_DIM);
    draw_text(PANEL_X, 71, "HIGH", 0, I_DIM);
    draw_text(PANEL_X, 98, "BALLS", 0, I_DIM);
  } else if (p == P_ENTRY) {
    char rank[] = "RANK  0";
    if (my_rank == 9) rank[5] = '1';
    else rank[6] = '1' + my_rank;
    draw_text(PANEL_X, 31, rank, 0, I_GOLD);
    draw_text(PANEL_X, 71, "ENTER YOUR NAME", 0, I_DIM);
    draw_text(PANEL_X, 124, "UP/DOWN  LETTER", 0, I_DIM);
    draw_text(PANEL_X, 135, "A NEXT   B BACK", 0, I_DIM);
    draw_text(PANEL_X, 146, "START    DONE", 0, I_DIM);
  }
  table_row = 0;
}

static void draw_game_panel(void) {
  static const char *const titles[] = { "LANES", "HOLE", "MISSION", "", "NEW RECORD!" };
  char buf[16];
  s32 best = scores.top[0].score;
  if (g.manual && g.score > best) best = g.score;
  set_label(T_SCORE, number(buf + 16, g.score, ""));
  set_label(T_HIGH, number(buf + 16, best, ""));
  if (g.nmsg) {
    int id = g.msgs[0].title;
    set_label(T_MSG, id != MSG_BALLS ? titles[id] : g.balls > 1 ? "2 BALLS LEFT" : "LAST BALL");
    set_label(T_PTS, g.msgs[0].pts ? number(buf + 16, g.msgs[0].pts, "+") : "");
  } else { set_label(T_MSG, ""); set_label(T_PTS, ""); }
}

static void draw_table_row(int i, int color) {
  char line[15], buf[12];
  const Entry *e = &scores.top[i];
  for (int k = 0; k < 14; k++) line[k] = ' ';
  line[14] = 0;
  if (i == 9) line[0] = '1';
  line[1] = i == 9 ? '0' : '1' + i;
  for (int k = 0; k < NAME_LEN; k++) line[3 + k] = e->name[k];
  const char *n = number(buf + 12, e->score, "");
  int len = (int)(buf + 11 - n);
  for (int k = 0; k < len; k++) line[14 - len + k] = n[k];
  draw_text(PANEL_X, 44 + 11 * i, line, 0, color);
}

static void draw_table_panel(void) {
  if (table_row < NSCORES) {                        // one row per frame, the demo keeps running beside it
    draw_table_row(table_row, table_row == 0 ? I_GOLD : I_TEXT);
    table_row++;
  } else if (my_rank >= 0 && state == S_TABLE && dbg_frames % 16 == 0)
    draw_table_row(my_rank, dbg_frames & 16 ? I_GOLD : I_DIM);
  set_label(T_HEAD, state == S_TABLE && dbg_frames & 64 ? "PRESS START" : "HIGH SCORES");
}

static void draw_entry_panel(void) {
  char buf[16];
  set_label(T_SCORE, number(buf + 16, g.score, ""));
  for (int i = 0; i < NAME_LEN; i++) {
    int x = PANEL_X + i * 20, here = i == entry.pos;
    draw_char(x, 88, entry.name[i], 1, here ? I_GOLD : I_TEXT);
    fill(x, 111, 12, 2, here ? (state_t & 16 ? I_PANEL : I_GOLD) : I_DIM);
  }
}

// ---------------------------------------------------------------- pause menu, drawn over the table
enum { M_RESUME, M_RESTART, M_QUIT, M_COUNT, MENU_X = 16, MENU_Y = 48, MENU_W = 80, MENU_H = 68 };
static int menu_sel;

static void draw_menu(void) {
  static const char *const items[M_COUNT] = { "RESUME", "RESTART", "QUIT" };
  for (int i = 0; i < M_COUNT; i++) {
    int y = MENU_Y + 23 + i * 14, here = i == menu_sel;
    draw_text(MENU_X + 12, y, here ? ">" : " ", 0, I_GOLD);
    draw_text(MENU_X + 24, y, items[i], 0, here ? I_GOLD : I_TEXT);
  }
}

static void restore(int x, int y, int w, int h) {   // puts the table's background back
  for (int r = y; r < y + h; r++)
    for (int c = x / 2; c < (x + w) / 2; c++) VRAM[r * 120 + c] = bg_bitmap[r * 120 + c];
}

// ---------------------------------------------------------------- flow
static int fade, swallow;
static void (*pending)(void);                       // runs when the screen is black

static void go(int to) {
  state = to;
  state_t = 0;
  sound_volume(to == S_DEMO ? 3 : 7);
}

static void fade_to(void (*next)(void)) { pending = next; }

static void copy_screen(const u16 *bitmap, const u16 *palette) {
  DMA3SAD = (u32)bitmap; DMA3DAD = (u32)VRAM; DMA3CNT = 9600 | 1u << 26 | 1u << 31;
  for (int i = 0; i < 256; i++) BG_PAL[i] = palette[i];
}

static void load_table(void) {
  copy_screen(bg_bitmap, bg_palette);
  for (int i = 0; i < LAMPS; i++) lamp_state[i] = 0;
  draw_text(PANEL_X, 4, "PINBALL", 1, I_GOLD);
  panel = P_NONE;
  open_panel(P_GAME);
  hide_banner();
}

static void start_title(void) {
  go(S_TITLE);
  sound_stop();
  copy_screen(title_bitmap, title_palette);
  for (int i = 0; i < 128; i++) hide(i);
  banner.text = 0;
  panel = P_NONE;
  draw_text(54, 119, "PRESS START", 1, I_BLINK);
  if (scores.top[0].score > 0) {
    char buf[12], line[24] = "TOP  ";
    int n = 5;
    for (int i = 0; i < NAME_LEN; i++) line[n++] = scores.top[0].name[i];
    line[n++] = ' '; line[n++] = ' ';
    for (const char *p = number(buf + 12, scores.top[0].score, ""); *p; p++) line[n++] = *p;
    line[n] = 0;
    draw_text((120 - n * 3) & ~1, 145, line, 0, I_TEXT);
  }
}

static void start_demo(void) {
  load_table();
  go(S_DEMO);
  game_new(0);
}

static void start_ready(void) {
  load_table();
  g.best[1] = scores.top[0].score;                  // beating it gives NEW RECORD!
  go(S_READY);
  game_new(1);
  show_banner("READY?", -1, 0x7fff);
}

static void start_game(void) {                      // from anywhere
  sound_stop();
  sound_volume(7);
  sound_play(SFX_START);
  fade_to(start_ready);
}

static void open_menu(void) {
  go(S_MENU);
  sound_stop();
  sound_play(SFX_TICK);
  hide_banner();
  menu_sel = M_RESUME;
  fill(MENU_X, MENU_Y, MENU_W, MENU_H, I_GOLD);
  fill(MENU_X + 2, MENU_Y + 1, MENU_W - 4, MENU_H - 2, I_PANEL);
  draw_text(MENU_X + 22, MENU_Y + 6, "PAUSED", 0, I_DIM);
  draw_menu();
}

static void update_menu(int keys, int hit) {
  int d = (hit & (K_DOWN | K_SELECT) ? 1 : 0) - (hit & K_UP ? 1 : 0);
  if (d) { menu_sel = (menu_sel + d + M_COUNT) % M_COUNT; draw_menu(); sound_play(SFX_TICK); }
  if (hit & (K_START | K_B) || (hit & K_A && menu_sel == M_RESUME)) {
    restore(MENU_X, MENU_Y, MENU_W, MENU_H);
    go(S_PLAY);
    swallow = keys;                                 // the key that closed the menu must not flip or launch
  } else if (hit & K_A) {
    if (menu_sel == M_RESTART) start_game();
    else { sound_play(SFX_TICK); fade_to(start_demo); }
  }
}

static void end_game(void) {
  hide_banner();
  my_rank = scores_rank(g.score);
  if (my_rank < 0) { go(S_TABLE); open_panel(P_TABLE); return; }
  for (int i = 0; i <= NAME_LEN; i++) entry.name[i] = scores.last_name[i];
  entry.pos = entry.repeat = 0;
  go(S_ENTRY);
  open_panel(P_ENTRY);
}

static void play(int keys) {
  static const char *const names[] = { "", "BALL 3", "BALL 2" };
  int balls = g.balls;
  game_update((keys & KEYS_LEFT) != 0, (keys & KEYS_RIGHT) != 0);
  if (g.balls < balls && g.balls > 0) show_banner(names[g.balls], 70, 0x7fff);
  if (g.over_t > 0) show_banner("GAME\nOVER", -1, 0x47bf);
}

static void update_entry(int keys, int hit) {
  static const char letters[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-! ";
  enum { N = sizeof letters - 1 };
  if (state_t < 20) return;                         // ignore flipper mashing at the end of the game
  int dir = (keys & K_UP ? 1 : 0) - (keys & K_DOWN ? 1 : 0);
  entry.repeat = dir ? entry.repeat + 1 : 0;
  if (dir && (entry.repeat == 1 || (entry.repeat > 20 && entry.repeat % 5 == 0))) {
    int k = 0;
    while (k < N - 1 && letters[k] != entry.name[entry.pos]) k++;
    entry.name[entry.pos] = letters[(k + dir + N) % N];
    sound_play(SFX_TICK);
  }
  if (hit & (K_B | K_LEFT) && entry.pos > 0) { entry.pos--; sound_play(SFX_TICK); }
  else if (hit & K_RIGHT && entry.pos < NAME_LEN - 1) { entry.pos++; sound_play(SFX_TICK); }
  else if (hit & K_START || (hit & K_A && entry.pos == NAME_LEN - 1)) {
    int blank = 1;
    for (int i = 0; i < NAME_LEN; i++) if (entry.name[i] != ' ') blank = 0;
    scores_add(my_rank, blank ? "AAA" : entry.name, g.score);
    sound_play(SFX_LANES);
    go(S_TABLE);
    open_panel(P_TABLE);
  } else if (hit & K_A) { entry.pos++; sound_play(SFX_OK); }
}

static void update(int keys, int hit) {
  if (pending) {                                    // fading out: everything stands still
    if (++fade >= 16) { fade = 16; pending(); pending = 0; }
    BLDY = fade;
    return;
  }
  if (fade > 0) BLDY = --fade;
  if (banner.t > 0 && --banner.t == 0) hide_banner();
  state_t++;
  switch (state) {
    case S_TITLE:
      BG_PAL[I_BLINK] = state_t % 48 < 32 ? bg_palette[I_GOLD] : bg_palette[I_PANEL];
      if (hit & (K_START | K_A)) start_game();
      else if (state_t > 60 * 5) fade_to(start_demo);
      break;
    case S_DEMO:
      if (hit & K_START) { start_game(); break; }
      if (g.over_t == 1 || state_t > 60 * 60) { fade_to(start_title); break; }
      game_update(0, 0);
      if (state_t % 96 == 1) show_banner("PRESS\nSTART", 64, bg_palette[I_GOLD]);
      // Show the high scores now and then, once there are any.
      open_panel(scores.top[0].score > 0 && state_t % 1200 >= 720 ? P_TABLE : P_GAME);
      break;
    case S_READY:
      if (state_t < 96) break;
      go(S_PLAY);
      show_banner("GO!", 45, 0x47bf);
      sound_play(SFX_GO);
      break;
    case S_PLAY:
      if (hit & K_START && g.over_t <= 0) open_menu();
      else if (g.over_t == 1) end_game();
      else play(keys);
      break;
    case S_MENU:
      update_menu(keys, hit);
      break;
    case S_ENTRY:
    case S_TABLE:
      g.over_t = 2;                                 // table at rest: flippers drop, no new game
      game_update(0, 0);
      if (state == S_ENTRY) update_entry(keys, hit);
      else if (hit & K_START) start_game();
      else if (state_t > 60 * 30) fade_to(start_title);
      break;
  }
}

int main(void) {
  DISPCNT = 0x80;                                   // blank while loading
  for (int i = 0; i < 48; i++) OBJ_PAL[i] = obj_palette[i];
  for (int i = 0; i < OBJ_WORDS; i++) OBJ_VRAM[i] = obj_tiles[i];
  scores_load();
  sound_init();
  game_init(0x5eed);
  g.best[0] = 0x7fffffff;                           // the demo never sets records
  start_title();
  fade = 16;
  BLDCNT = 3 << 6 | 0x3f;                           // fade everything to black by BLDY
  BLDY = fade;
  DISPCNT = 4 | 1 << 6 | 1 << 10 | 1 << 12;         // mode 4, 1D sprite tiles, BG2, sprites

  int prev = 0;
  for (;;) {
    while (VCOUNT != 160) {}
    TM2CNT_H = 0; TM2CNT_L = 0; TM2CNT_H = 0x81;    // 64 cycle ticks
    if (state != S_TITLE) { draw_sprites(); draw_lamps(); }
    if (panel == P_GAME) draw_game_panel();
    else if (panel == P_TABLE) draw_table_panel();
    else if (panel == P_ENTRY) draw_entry_panel();
    sound_update();
    dbg_frames++;

    int keys = ~KEYINPUT & 0x3ff, hit = keys & ~prev;
    prev = keys;
    swallow &= keys;
    keys &= ~swallow;
    if (hit) game_stir(dbg_frames);
    int before = state;
    update(keys, hit);

    u32 load = TM2CNT_L;
    if (state != before) { if (load > dbg_worst_change) dbg_worst_change = load; }
    else if (load > dbg_worst) dbg_worst = load;
    if (load > 4389) dbg_missed++;
    while (VCOUNT == 160) {}
  }
}
