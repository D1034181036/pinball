// Port of trashposts/public/assets/js/pinball.js. Keep the order of the steps the same as there.
#include "game.h"
#include "table_data.h"

#define R 4.5
#define FL 26
#define FR 3
#define REST Q24(0.45)
#define UP Q24(-0.45)
#define FLIP_Y Q16(232)
#define SAUCER_X Q16(28)
#define SAUCER_Y Q16(107)
#define BALL_REST_Y Q16(PLUNGER_Y - R)
#define DRAIN_Y Q16(262)
#define VMAX VEL(650)
// The plunger sits this much higher than on the web, so launches lose the energy of that climb: 2 * 380 * 52.
#define LIFT_V2 39520

Game g;

static struct { int f, phase, t, still, wait; s32 aim; } cradle;    // f: -1 none, else flipper index
static int catch_cool;
static u32 seed_state = 1;

static const s32 bumper_xy[3][2] = { { Q16(58), Q16(70) }, { Q16(84), Q16(104) }, { Q16(110), Q16(70) } };

static u32 rnd(void) {
  u32 x = seed_state;
  x ^= x << 13; x ^= x >> 17; x ^= x << 5;
  return seed_state = x;
}
void game_stir(u32 n) { seed_state ^= n * 2654435761u; if (!seed_state) seed_state = 1; rnd(); }
#ifdef FIXED_RANDOM                             // lockstep comparison in test/
u32 fixed_random = 0x8000;                      // Q16, 0..1
static s32 rnd_to(s32 n) { return (s32)(((u64)fixed_random * (u32)n) >> 16); }
#else
static s32 rnd_to(s32 n) { return (s32)(((u64)rnd() * (u32)n) >> 32); }     // 0 .. n-1
#endif

static inline s32 mul24(s32 a, s32 b) { return (s32)(((s64)a * b) >> 24); }
static inline s32 absi(s32 v) { return v < 0 ? -v : v; }
static inline s32 clamp(s32 v, s32 lo, s32 hi) { return v < lo ? lo : v > hi ? hi : v; }

static u32 isqrt64(u64 v) {
  u64 r = 0, bit = 1ull << 54;
  while (bit > v) bit >>= 2;
  while (bit) {
    if (v >= r + bit) { v -= r + bit; r = (r >> 1) + bit; }
    else r >>= 1;
    bit >>= 2;
  }
  return (u32)r;
}

// a / b in Q24 for a < b < 2^31, bit by bit: see gba.ld for why there is no 64 bit division.
static s32 fraction24(u32 a, u32 b) {
  s32 q = 0;
  for (int i = 0; i < 24; i++) {
    a <<= 1; q <<= 1;
    if (a >= b) { a -= b; q |= 1; }
  }
  return q;
}

static inline u64 sq2(s32 a, s32 b) { return (u64)((s64)a * a + (s64)b * b); }
static inline int within(s32 dx, s32 dy, s32 r) { return sq2(dx, dy) < (u64)((s64)r * r); }
static inline u64 speed2(void) { return sq2(g.ball.vx, g.ball.vy); }
static inline int slower(s32 v) { return speed2() < (u64)((s64)v * v); }

static void say(int title, s32 pts, int t) {
  g.score += pts;
  if (g.nmsg < 4) g.msgs[g.nmsg++] = (Msg){ title, t, pts };
}

static void complete_mission(int i) {
  if (g.mission[i]) return;
  g.mission[i] = 1;
  if (g.mission[0] && g.mission[1]) {
    say(MSG_MISSION, 5000, FRAMES(2.5));
    game_event(EV_MISSION);
    g.mission[0] = g.mission[1] = 0;
  }
}

static void reset_ball(void) {
  g.ball = (Ball){ Q16(170), BALL_REST_Y, 0, 0, 0 };
  g.launch_t = FRAMES(0.9) + rnd_to(31);
  g.plunging = 0;
  cradle.f = -1;
}

void game_new(int manual) {
  g.manual = manual;
  g.score = 0; g.balls = 3; g.nmsg = 0;
  g.lanes_flash = g.saucer_hold = g.saucer_cool = 0;
  g.over_t = g.drain_t = g.stuck_t = 0;
  g.pull = 0;
  for (int i = 0; i < 3; i++) g.lane[i] = 0;
  g.mission[0] = g.mission[1] = 0;
  for (int i = 0; i < 2; i++) { g.flip[i].up = 0; g.flip[i].hold = g.flip[i].cool = 0; }
  reset_ball();
}

// Series are exact to about 1e-6 in the flippers' range of +-0.45 rad.
static void flip_trig(Flipper *f) {
  s32 a = f->ang, a2 = mul24(a, a);
  s32 s = Q24(1.0) - mul24(a2, Q24(1 / 42.0));
  s = Q24(1.0) - mul24(mul24(a2, Q24(1 / 20.0)), s);
  s = Q24(1.0) - mul24(mul24(a2, Q24(1 / 6.0)), s);
  f->sin = mul24(a, s);
  s32 c = Q24(1.0) - mul24(a2, Q24(1 / 30.0));
  c = Q24(1.0) - mul24(mul24(a2, Q24(1 / 12.0)), c);
  f->cos = Q24(1.0) - mul24(a2 >> 1, c);
}

void game_init(u32 seed) {
  game_stir(seed);
  for (int i = 0; i < 2; i++) {
    g.flip[i] = (Flipper){ .x = i ? Q16(118) : Q16(50), .dir = i ? -1 : 1, .ang = REST };
    flip_trig(&g.flip[i]);
  }
  game_new(0);
}

typedef struct { s32 nx, ny, vn; } Hit;

// Pushes the ball out of a circle and bounces it. e1 is 1 + restitution.
static int collide(s32 px, s32 py, s32 rad, s32 svx, s32 svy, s32 e1, Hit *h) {
  Ball *b = &g.ball;
  s32 dx = b->x - px, dy = b->y - py;
  if (dx >= rad || dx <= -rad || dy >= rad || dy <= -rad) return 0;
  u64 d2 = sq2(dx, dy);
  if (d2 >= (u64)((s64)rad * rad)) return 0;
  s32 d = (s32)isqrt64(d2);
  if (d < 1024) return 0;                       // centre on the surface: cannot happen at VMAX
  // 1 / d in Q24, from a 32 bit division and one Newton step.
  s32 inv = (s32)((0xffffffffu / (u32)d) << 8);
  s64 err = (1ll << 40) - (s64)d * inv;
  inv += (s32)((err * inv) >> 40);
  s32 nx = (s32)(((s64)dx * inv) >> 16), ny = (s32)(((s64)dy * inv) >> 16);
  b->x = px + mul24(nx, rad);
  b->y = py + mul24(ny, rad);
  s32 vn = mul24(b->vx - svx, nx) + mul24(b->vy - svy, ny);
  if (vn < 0) {
    s32 j = mul24(e1, vn);
    b->vx -= mul24(j, nx);
    b->vy -= mul24(j, ny);
  }
  h->nx = nx; h->ny = ny; h->vn = vn;
  return 1;
}

static int collide_seg(const Seg *s, Hit *h) {
  s32 x = g.ball.x, y = g.ball.y;
  if (x < s->bx0 || x > s->bx1 || y < s->by0 || y > s->by1) return 0;
  s32 t = clamp(mul24(x - s->x, s->ux) + mul24(y - s->y, s->uy), 0, s->len);
  return collide(s->x + mul24(t, s->ux), s->y + mul24(t, s->uy), Q16(R), 0, 0, s->e1, h);
}

// Closest point of a flipper to (x, y); returns the distance from the pivot along it.
static s32 flip_closest(const Flipper *f, s32 x, s32 y, s32 *cx, s32 *cy) {
  s32 ux = f->dir > 0 ? f->cos : -f->cos, uy = f->sin;
  s32 t = clamp(mul24(x - f->x, ux) + mul24(y - FLIP_Y, uy), 0, Q16(FL));
  *cx = f->x + mul24(t, ux);
  *cy = FLIP_Y + mul24(t, uy);
  return t;
}

static void move_flippers(void) {
  for (int i = 0; i < 2; i++) {
    Flipper *f = &g.flip[i];
    if (f->up && !f->was) game_event(EV_FLIP);
    f->was = f->up;
    s32 target = f->up ? UP : REST, next;
    if (target < f->ang) { next = f->ang - (f->up ? VEL(28) : VEL(16)); if (next < target) next = target; }
    else { next = f->ang + (f->up ? VEL(28) : VEL(16)); if (next > target) next = target; }
    f->w = next - f->ang;
    if (f->w) { f->ang = next; flip_trig(f); }
  }
}

static void light_lane(int i) {
  if (g.lanes_flash <= 0 && !g.lane[i]) { g.lane[i] = 1; g.score += 50; game_event(EV_LANE); }
}

static void substep(void) {
  Ball *b = &g.ball;
  Hit h;
  move_flippers();
  if (g.saucer_hold > 0) return;

  b->vy += Q24(380.0 / 480 / 480);
  b->x += b->vx >> 8;
  b->y += b->vy >> 8;

  for (int i = 0; i < NSEG; i++) collide_seg(&segs[i], &h);
  if (b->x > Q16(150)) collide(clamp(b->x, Q16(164), Q16(176)), Q16(PLUNGER_Y) + g.pull * PULL, Q16(R), 0, 0, Q24(1.0), &h);

  if (b->x < Q16(160)) b->out = 1;
  if (b->out && collide_seg(&gate_seg, &h) && h.vn < -VEL(20)) {
    b->vx += mul24(h.nx, VEL(140)); b->vy += mul24(h.ny, VEL(140));
    if (g.gate_hit <= 0) game_event(EV_POST);
    g.gate_hit = FRAMES(0.12);
  }
  for (int i = 0; i < 3; i++) {
    if (!collide(bumper_xy[i][0], bumper_xy[i][1], Q16(10 + R), 0, 0, Q24(1.6), &h)) continue;
    b->vx += mul24(h.nx, VEL(160)); b->vy += mul24(h.ny, VEL(160));
    g.bump_hit[i] = FRAMES(0.15);
    g.score += 100;
    game_event('A' + i);
    light_lane(i);
  }
  if (collide(Q16(34.1), Q16(29.8), Q16(3 + R), 0, 0, Q24(1.7), &h) && h.vn < -VEL(20)) {
    const s32 *k = rebound_kick[rnd_to(71)];
    b->vx = k[0]; b->vy = k[1];
    g.rebound_hit = FRAMES(0.12);
    g.score += 10;
    game_event('R');
  }
  for (int i = 0; i < 2; i++) {
    if (!collide_seg(&sling_segs[i], &h) || h.vn >= -VEL(15)) continue;
    s32 add = VEL(300) - (mul24(b->vx, h.nx) + mul24(b->vy, h.ny));
    if (add > 0) { b->vx += mul24(h.nx, add); b->vy += mul24(h.ny, add); }
    g.sling_hit[i] = FRAMES(0.12);
    g.score += 10;
    game_event('S' + i);
  }
  if (b->y > Q16(200)) {
    for (int i = 0; i < 2; i++) {
      const Flipper *f = &g.flip[i];
      s32 cx, cy, d = flip_closest(f, b->x, b->y, &cx, &cy);
      s32 v = (s32)(((s64)f->w * d) >> 16);
      collide(cx, cy, Q16(R + FR), mul24(v, f->dir > 0 ? -f->sin : f->sin), mul24(v, f->cos), Q24(1.3), &h);
    }
  }

  u64 v2 = speed2();
  if (v2 > (u64)((s64)VMAX * VMAX)) {
    s32 k = fraction24(VMAX, isqrt64(v2));
    b->vx = mul24(b->vx, k); b->vy = mul24(b->vy, k);
  }
}

// Where the ball will be after t seconds, without gravity.
#define AHEAD(v, t) ((s32)(((s64)(v) * Q16((t) * 480)) >> 24))

static void ai(int i) {
  Flipper *f = &g.flip[i];
  if (i == cradle.f) return;
  if (f->hold > 0) { if (--f->hold <= 0) { f->up = 0; f->cool = FRAMES(0.12); } return; }
  if (f->cool > 0) { f->cool--; return; }
  s32 px = g.ball.x + AHEAD(g.ball.vx, 0.03), py = g.ball.y + AHEAD(g.ball.vy, 0.03), cx, cy;
  s32 t = flip_closest(f, px, py, &cx, &cy);
  if (t > Q16(0.4 * FL) && py < cy + Q16(2) && within(px - cx, py - cy, Q16(R + FR + 10)) && g.ball.vy > -VEL(40)) {
    f->up = 1;
    f->hold = 9 + (rnd_to(36) + 4) / 10;        // 0.14 to 0.2 s
  }
}

static void brain(void) {
  Ball *b = &g.ball;
  s32 cx, cy;
  if (cradle.f >= 0) {
    Flipper *f = &g.flip[cradle.f];
    s32 t = flip_closest(f, b->x, b->y, &cx, &cy);
    int near = within(b->x - cx, b->y - cy, Q16(R + FR + 4));
    cradle.t++;
    if (cradle.phase == 1) {
      if ((!near && cradle.t > 24) || cradle.t > 180) { f->up = 0; f->cool = FRAMES(0.12); cradle.f = -1; }
      else {
        cradle.still = near && slower(VEL(25)) ? cradle.still + 1 : 0;
        if (cradle.still > cradle.wait) { cradle.phase = 2; cradle.t = 0; f->up = 0; }
      }
    } else if (t >= cradle.aim || cradle.t > 72 || (!near && cradle.t > 9)) {
      f->up = 1; f->hold = FRAMES(0.18); cradle.f = -1;
    }
  } else if (catch_cool <= 0 && b->out && b->vy > 0 && slower(VEL(260))) {
    int i = b->x < Q16(84) ? 0 : 1;
    Flipper *f = &g.flip[i];
    int side = i ? b->x > Q16(168 - 52) : b->x < Q16(52);
    if (side && !f->up && f->hold <= 0 && f->cool <= 0) {
      s32 px = b->x + AHEAD(b->vx, 0.12), py = b->y + AHEAD(b->vy, 0.12);
      flip_closest(f, px, py, &cx, &cy);
      if (within(px - cx, py - cy, Q16(R + FR + 6)) && py < cy + Q16(2)) {
        f->up = 1;
        cradle.f = i; cradle.phase = 1; cradle.t = cradle.still = 0;
        cradle.wait = 15 + rnd_to(36);
        cradle.aim = Q16(0.6 * FL) + rnd_to(Q16(0.15 * FL));
        catch_cool = FRAMES(0.5);
      }
    }
  }
  if (catch_cool > 0) catch_cool--;
  ai(0); ai(1);
}

// v is the launch speed of the web version, Q8 units per second.
static s32 launch_speed(s32 v) {
  s64 v2 = (s64)v * v - ((s64)LIFT_V2 << 16);
  s32 r = v2 > 0 ? (s32)isqrt64((u64)v2) : 0;
  if (r < 40 << 8) r = 40 << 8;
  return (s32)(((s64)r * Q24(1 / 480.0)) >> 8);
}

void game_update(int left, int right) {
  Ball *b = &g.ball;
  if (g.nmsg && --g.msgs[0].t <= 0) {
    g.nmsg--;
    for (int i = 0; i < g.nmsg; i++) g.msgs[i] = g.msgs[i + 1];
  }
  if (g.over_t > 0 || g.drain_t > 0) {
    if (g.manual) { g.flip[0].up = left; g.flip[1].up = right; }
    for (int i = 0; i < SUB; i++) move_flippers();
  }
  if (g.over_t > 0) { if (--g.over_t <= 0) game_new(g.manual); return; }
  if (g.drain_t > 0) {
    if (--g.drain_t > 0) return;
    if (--g.balls > 0) { reset_ball(); say(MSG_BALLS, 0, FRAMES(1.5)); return; }
    g.over_t = FRAMES(3);
    if (g.score > g.best[g.manual]) {
      g.best[g.manual] = g.score;
      say(MSG_RECORD, 0, FRAMES(3));
      game_event(EV_RECORD);
    } else game_event(EV_OVER);
    return;
  }

  int in_lane = b->x > Q16(164);
  int ready = in_lane && b->y > Q16(PLUNGER_Y - 12) && absi(b->vy) < VEL(5);
  int charging = 0;
  s32 fire = 0;
  if (g.manual) {
    int pressed = left || right;
    if (g.plunging && !pressed) {
      g.plunging = 0;
      fire = (150 << 8) + ((g.pull * 500) >> 8) - (s32)(((s64)g.pull * rnd_to(25 << 8)) >> 16);
    } else if (g.plunging || (ready && pressed)) g.plunging = charging = 1;
  } else {
    if (ready && g.launch_t <= 0) g.launch_t = FRAMES(0.9);
    charging = in_lane && g.launch_t > 0;
    if (charging && --g.launch_t <= 0) fire = (590 << 8) + rnd_to(50 << 8);
  }
  if (fire) game_event(EV_LAUNCH);
  if (charging) { g.pull += g.manual ? Q16(1 / 33.0) : Q16(1 / 54.0); if (g.pull > Q16(1.0)) g.pull = Q16(1.0); }
  else if (!fire) { g.pull -= Q16(0.2); if (g.pull < 0) g.pull = 0; }

  if (g.manual) { g.flip[0].up = left; g.flip[1].up = right; }
  else brain();
  for (int i = 0; i < SUB; i++) substep();

  if (charging || fire) {
    b->x = Q16(170); b->y = BALL_REST_Y + g.pull * PULL;
    b->vx = 0; b->vy = fire ? -launch_speed(fire) : 0;
  }

  if (g.lanes_flash > 0) {
    if (--g.lanes_flash <= 0) g.lane[0] = g.lane[1] = g.lane[2] = 0;
  } else if (g.lane[0] && g.lane[1] && g.lane[2]) {
    g.lanes_flash = FRAMES(1);
    say(MSG_LANES, 1000, FRAMES(1.6));
    game_event(EV_LANES);
    complete_mission(1);
  }

  if (g.saucer_cool > 0) g.saucer_cool--;
  if (g.saucer_hold > 0) {
    if (--g.saucer_hold <= 0) {
      static const s32 kick[3][2] = { { VEL(280), VEL(-105) }, { VEL(240), VEL(-160) }, { VEL(150), VEL(-370) } };
      s32 r = rnd_to(10);
      const s32 *k = kick[r < 5 ? 0 : r < 9 ? 1 : 2];
      b->vx = k[0] + rnd_to(VEL(30)) - VEL(15);
      b->vy = k[1] + rnd_to(VEL(20)) - VEL(10);
      g.saucer_cool = FRAMES(1.2);
      game_event(EV_KICK);
    }
  } else if (g.saucer_cool <= 0 && within(b->x - SAUCER_X, b->y - SAUCER_Y, Q16(9)) && slower(VEL(600))) {
    b->x = SAUCER_X; b->y = SAUCER_Y; b->vx = b->vy = 0;
    g.saucer_hold = FRAMES(1);
    game_event('H');
    say(MSG_HOLE, 500, FRAMES(1.6));
    complete_mission(0);
  }

  int cradled = 0;
  for (int i = 0; i < 2; i++) {
    s32 cx, cy;
    if (!g.flip[i].up) continue;
    flip_closest(&g.flip[i], b->x, b->y, &cx, &cy);
    if (within(b->x - cx, b->y - cy, Q16(R + FR + 2))) cradled = 1;
  }
  if (!in_lane && !cradled && g.saucer_hold <= 0 && slower(VEL(15))) {
    if (++g.stuck_t > 90) { b->vx += rnd_to(VEL(160)) - VEL(80); b->vy -= VEL(120); g.stuck_t = 0; }
  } else g.stuck_t = 0;

  for (int i = 0; i < 3; i++) if (g.bump_hit[i] > 0) g.bump_hit[i]--;
  for (int i = 0; i < 2; i++) if (g.sling_hit[i] > 0) g.sling_hit[i]--;
  if (g.rebound_hit > 0) g.rebound_hit--;
  if (g.gate_hit > 0) g.gate_hit--;

  if (b->y > DRAIN_Y) {
    for (int i = 0; i < 2; i++) { g.flip[i].up = 0; g.flip[i].hold = 0; }
    g.drain_t = FRAMES(1);
    game_event('D');
  }
}
