#include "scores.h"

#ifdef HOST_SRAM                                // test/scores_test.c
extern u8 host_sram[];
#define SRAM host_sram
#else
#define SRAM ((volatile u8 *)0x0e000000)        // 8 bit bus: byte access only
// Emulators and flash carts look for this text to pick the save type.
__attribute__((used, aligned(4))) const char save_type[] = "SRAM_V113";
#endif

#define MAGIC 0x31534250                        // "PBS1"
#define COPY_STRIDE 512

Scores scores;

static u32 checksum(const Scores *s) {
  const u8 *p = (const u8 *)s;
  u32 h = 2166136261u;
  for (unsigned i = 0; i < sizeof *s - sizeof s->sum; i++) h = (h ^ p[i]) * 16777619u;
  return h;
}

static void set_name(char *to, const char *from) {
  for (int i = 0; i < NAME_LEN; i++) to[i] = from[i];
  to[NAME_LEN] = 0;
}

// Two copies are written one after the other, so switching off while saving cannot lose the table.
static void save(void) {
  scores.magic = MAGIC;
  scores.sum = checksum(&scores);
  const u8 *p = (const u8 *)&scores;
  for (int c = 0; c < 2; c++)
    for (unsigned i = 0; i < sizeof scores; i++) SRAM[c * COPY_STRIDE + i] = p[i];
}

void scores_load(void) {
  u8 *p = (u8 *)&scores;
  for (int c = 0; c < 2; c++) {
    for (unsigned i = 0; i < sizeof scores; i++) p[i] = SRAM[c * COPY_STRIDE + i];
    if (scores.magic == MAGIC && scores.sum == checksum(&scores)) return;
  }
  for (unsigned i = 0; i < sizeof scores; i++) p[i] = 0;
  for (int i = 0; i < NSCORES; i++) set_name(scores.top[i].name, "---");
  set_name(scores.last_name, "AAA");
}

int scores_rank(s32 score) {
  if (score <= 0) return -1;
  for (int i = 0; i < NSCORES; i++) if (score > scores.top[i].score) return i;      // ties go below
  return -1;
}

void scores_add(int rank, const char *name, s32 score) {
  for (int i = NSCORES - 1; i > rank; i--) scores.top[i] = scores.top[i - 1];
  set_name(scores.top[rank].name, name);
  scores.top[rank].score = score;
  set_name(scores.last_name, name);
  save();
}
