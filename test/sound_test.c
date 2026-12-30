// Plays every sound effect, one each 90 frames. Linked in place of main.c.
#include "../src/sound.h"
int main(void) {
  sound_init();
  for (int t = 0;; t++) {
    while (*(volatile u16 *)0x04000006 != 160) {}
    if (t % 90 == 30 && t / 90 < SFX_COUNT) sound_play(t / 90);
    sound_update();
    while (*(volatile u16 *)0x04000006 == 160) {}
  }
}
