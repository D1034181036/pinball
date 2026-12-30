// gcc -DHOST_SRAM test/scores_test.c src/scores.c
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "../src/scores.h"
u8 host_sram[32768];

int main(void) {
  memset(host_sram, 0xff, sizeof host_sram);            // new cartridge
  scores_load();
  assert(scores.top[0].score == 0 && !strcmp(scores.top[0].name, "---") && !strcmp(scores.last_name, "AAA"));
  assert(scores_rank(0) == -1 && scores_rank(10) == 0);
  for (int i = 1; i <= 10; i++) { int r = scores_rank(i * 100); assert(r == 0); scores_add(r, "BOB", i * 100); }
  assert(scores.top[0].score == 1000 && scores.top[9].score == 100);
  assert(scores_rank(100) == -1 && scores_rank(110) == 9 && scores_rank(500) == 6 && scores_rank(550) == 5);
  scores_add(6, "KEV", 500);                            // same score goes below, same names repeat
  assert(!strcmp(scores.top[5].name, "BOB") && !strcmp(scores.top[6].name, "KEV") && scores.top[9].score == 200);
  Scores before = scores;
  memset(&scores, 0, sizeof scores); scores_load();
  assert(!memcmp(&before, &scores, sizeof scores));
  host_sram[20] ^= 1; memset(&scores, 0, sizeof scores); scores_load();     // first copy damaged
  assert(!memcmp(&before, &scores, sizeof scores));
  host_sram[512 + 20] ^= 1; scores_load();              // both damaged
  assert(scores.top[0].score == 0 && !strcmp(scores.last_name, "AAA"));
  puts("scores ok");
  return 0;
}
