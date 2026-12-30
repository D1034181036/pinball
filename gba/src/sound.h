#pragma once
#include "types.h"

typedef enum {
  SFX_FLIP, SFX_BUMP0, SFX_BUMP1, SFX_BUMP2, SFX_SLING, SFX_POST, SFX_LANE, SFX_LANES, SFX_HOLE, SFX_KICK,
  SFX_LAUNCH, SFX_DRAIN, SFX_MISSION, SFX_RECORD, SFX_OVER, SFX_START, SFX_GO, SFX_TICK, SFX_OK, SFX_COUNT
} Sfx;

void sound_init(void);
void sound_play(Sfx id);
void sound_update(void);                        // once per frame
void sound_stop(void);
void sound_volume(int v);                       // 0..7
