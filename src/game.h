// Physics and rules. No hardware access, so it also builds on the PC (see test/).
#pragma once
#include "types.h"

// Fixed point: positions are Q16 table units; velocities (units per substep), angles and unit vectors are Q24.
#define SUB 8
#define QF(x, bits) ((s32)((x) * (double)(1 << (bits)) + ((x) < 0 ? -0.5 : 0.5)))
#define Q16(x) QF(x, 16)
#define Q24(x) QF(x, 24)
#define VEL(x) Q24((x) / 480.0)                 // from units per second
#define FRAMES(s) ((int)((s) * 60 + 0.999))     // from seconds

typedef struct { s32 bx0, bx1, by0, by1, x, y, ux, uy, len, e1; } Seg;
typedef struct { s32 x, y, vx, vy; u8 out; } Ball;
typedef struct { s32 x, dir, ang, w, sin, cos; u8 up, was; s16 hold, cool; } Flipper;
typedef struct { u8 title; s16 t; s32 pts; } Msg;

enum { MSG_LANES, MSG_HOLE, MSG_MISSION, MSG_BALLS, MSG_RECORD };
// Scoring events use the letters of the web version's log: A B C bumpers, R rebound, S T slings, H hole, D drain.
enum { EV_FLIP = 'f', EV_POST = 'p', EV_LANE = 'l', EV_LANES = 'L', EV_KICK = 'k', EV_LAUNCH = 'u',
       EV_MISSION = 'M', EV_RECORD = 'N', EV_OVER = 'O' };

typedef struct {
  Ball ball;
  Flipper flip[2];
  s32 score, best[2];                           // best: 0 computer, 1 player
  int balls, manual;
  u8 lane[3], mission[2];                       // mission: 0 hole, 1 lanes
  s16 bump_hit[3], sling_hit[2], rebound_hit, gate_hit;
  int lanes_flash, saucer_hold, saucer_cool;
  int launch_t, stuck_t, over_t, drain_t, plunging;
  s32 pull;                                     // Q16, 0..1
  Msg msgs[4];
  int nmsg;
} Game;

extern Game g;

void game_init(u32 seed);
void game_new(int manual);
void game_update(int left, int right);          // one 1/60 s step
void game_event(int ev);                        // provided by the front end
void game_stir(u32 n);                          // mixes input timing into the random generator
