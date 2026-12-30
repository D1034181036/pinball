// PC build of the physics for compare.mjs.
// host traj <file>: one start per line (x y vx vy flips) -> positions after every frame
// host stat <games> <seed>: self-playing games -> one line of totals per game
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/game.h"

static int counts[256];
void game_event(int ev) { counts[ev & 255]++; }

int main(int argc, char **argv) {
  if (argc > 2 && !strcmp(argv[1], "traj")) {
    FILE *f = fopen(argv[2], "r");
    double x, y, vx, vy; int flips;
    game_init(1);
    while (fscanf(f, "%lf %lf %lf %lf %d", &x, &y, &vx, &vy, &flips) == 5) {
      game_new(1);
      for (int i = 0; i < 60; i++) { g.drain_t = 2; game_update(0, 0); }      // settle the flippers
      g.drain_t = g.launch_t = 0;
      g.ball = (Ball){ Q16(x), Q16(y), VEL(vx), VEL(vy), 1 };
      for (int i = 0; i < 120; i++) {
        int up = flips && i % 40 >= 20 && i % 40 < 30;
        game_update(up, up);
        printf("%.4f %.4f ", g.ball.x / 65536.0, g.ball.y / 65536.0);
      }
      printf("\n");
    }
    return 0;
  }
  if (argc > 2 && !strcmp(argv[1], "ai")) {     // like traj, but the computer plays
#ifdef FIXED_RANDOM
    extern u32 fixed_random;
    if (argc > 3) fixed_random = (u32)(atof(argv[3]) * 65536);
#endif
    FILE *f = fopen(argv[2], "r");
    double x, y, vx, vy; int flips;
    game_init(1);
    while (fscanf(f, "%lf %lf %lf %lf %d", &x, &y, &vx, &vy, &flips) == 5) {
      game_new(0);
      for (int i = 0; i < 60; i++) { g.drain_t = 2; game_update(0, 0); }
      g.drain_t = g.launch_t = 0;
      g.ball = (Ball){ Q16(x), Q16(y), VEL(vx), VEL(vy), 1 };
      for (int i = 0; i < 300; i++) {
        game_update(0, 0);
        printf("%.4f %.4f %d %d ", g.ball.x / 65536.0, g.ball.y / 65536.0, g.flip[0].up, g.flip[1].up);
      }
      printf("\n");
    }
    return 0;
  }
#ifdef FIXED_RANDOM
  extern u32 fixed_random;
  if (argc > 1 && !strcmp(argv[1], "launch")) { // whole first ball for 100 fixed random values
    for (int n = 0; n < 100; n++) {
      fixed_random = (u32)((n + 0.5) / 100 * 65536);
      game_init(1);
      for (int i = 0; i < 900 && g.drain_t <= 0; i++) {
        game_update(0, 0);
        printf("%.4f %.4f %.3f %.3f ", g.ball.x / 65536.0, g.ball.y / 65536.0, g.ball.vx * (480 / 16777216.0), g.ball.vy * (480 / 16777216.0));
      }
      printf("\n");
    }
    return 0;
  }
#endif
  int games = atoi(argv[2]);
  game_init(atoi(argv[3]));
  for (int n = 0; n < games; n++) {
    int frames = 0;
    memset(counts, 0, sizeof counts);
    game_new(0);
    while (g.over_t <= 0) { game_update(0, 0); frames++; }
    printf("%d %d", (int)g.score, frames);
    for (const char *p = "ABCRSTHDLM"; *p; p++) printf(" %d", counts[(int)*p]);
    printf("\n");
  }
  return 0;
}
