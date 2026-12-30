// Top ten table, kept in the cartridge's battery backed SRAM.
#pragma once
#include "types.h"

#define NSCORES 10
#define NAME_LEN 3

typedef struct { char name[NAME_LEN + 1]; s32 score; } Entry;       // score 0: empty place

typedef struct {
  u32 magic;
  Entry top[NSCORES];
  char last_name[NAME_LEN + 1];                 // offered at the next name entry
  u32 sum;
} Scores;

extern Scores scores;

void scores_load(void);                         // falls back to an empty table
int scores_rank(s32 score);                     // 0..9, or -1 if it does not make the table
void scores_add(int rank, const char *name, s32 score);             // also saves
