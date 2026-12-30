// Sound effects on the four built-in channels, after the ones of the web version.
// Channel use: SQ1 hits, SQ2 tunes, WAVE soft tones, NOISE clicks. A new sound replaces the old one on its channel.
#include "sound.h"

#define REG16(a) (*(volatile u16 *)(a))
#define SQ1_SWEEP REG16(0x04000060)
#define SQ1_ENV REG16(0x04000062)
#define SQ1_FREQ REG16(0x04000064)
#define SQ2_ENV REG16(0x04000068)
#define SQ2_FREQ REG16(0x0400006c)
#define WAVE_ON REG16(0x04000070)
#define WAVE_VOL REG16(0x04000072)
#define WAVE_FREQ REG16(0x04000074)
#define NOISE_ENV REG16(0x04000078)
#define NOISE_FREQ REG16(0x0400007c)
#define SOUNDCNT_L REG16(0x04000080)
#define SOUNDCNT_H REG16(0x04000082)
#define SOUNDCNT_X REG16(0x04000084)
#define WAVE_RAM ((volatile u16 *)0x04000090)

enum { SQ1, SQ2, WAVE, TONES };
enum { TRIANGLE, SINE, SAW, SHAPES };

typedef struct {
  u8 ch, shape, vol, frames;                    // vol 0..15; frames 0: no tone
  u16 f;                                        // Hz
  s32 slide;                                    // Q16 frequency ratio per frame
  const u16 *tune;                              // notes, 0 terminated; f and slide are unused then
  u8 step;                                      // frames between notes
  u8 n_vol, n_len;                              // noise volume 0..15, length in 1/256 s; 0: no noise
  u8 n_freq;                                    // low byte of the noise frequency register
} Sound;

#define SLIDE(from, to, frames) ((s32)(65536 * __builtin_pow((double)(to) / (from), 1.0 / (frames))))
#define SEC256(s) ((u8)((s) * 256))
#define NOISE(shift, div) ((shift) << 4 | (div))        // clock = 524288 / div / 2^(shift + 1)

static const u16 t_lanes[] = { 784, 988, 1175, 1568, 0 };
static const u16 t_mission[] = { 523, 659, 784, 1047, 0 };
static const u16 t_record[] = { 523, 659, 784, 1047, 1319, 1568, 0 };
static const u16 t_over[] = { 392, 330, 262, 0 };
static const u16 t_start[] = { 523, 659, 784, 1047, 784, 1047, 1319, 0 };
static const u16 t_go[] = { 784, 1568, 0 };
static const u16 t_ok[] = { 1047, 1568, 0 };

static const Sound sounds[SFX_COUNT] = {
  [SFX_FLIP] = { SQ1, 0, 7, 4, 150, SLIDE(150, 66, 4), .n_vol = 8, .n_len = SEC256(0.04), .n_freq = NOISE(5, 1) },
  [SFX_BUMP0] = { SQ1, 0, 11, 8, 523, SLIDE(523, 262, 8), .n_vol = 6, .n_len = SEC256(0.03), .n_freq = NOISE(4, 1) },
  [SFX_BUMP1] = { SQ1, 0, 11, 8, 659, SLIDE(659, 330, 8), .n_vol = 6, .n_len = SEC256(0.03), .n_freq = NOISE(4, 1) },
  [SFX_BUMP2] = { SQ1, 0, 11, 8, 784, SLIDE(784, 392, 8), .n_vol = 6, .n_len = SEC256(0.03), .n_freq = NOISE(4, 1) },
  [SFX_SLING] = { WAVE, TRIANGLE, 15, 6, 320, SLIDE(320, 120, 6), .n_vol = 7, .n_len = SEC256(0.04), .n_freq = NOISE(3, 3) },
  [SFX_POST] = { WAVE, SINE, 11, 4, 1200, 65536 },
  [SFX_LANE] = { WAVE, SINE, 15, 12, 1568, 65536 },
  [SFX_LANES] = { SQ2, 0, 10, 5, .tune = t_lanes, .step = 4 },
  [SFX_HOLE] = { WAVE, SAW, 15, 27, 700, SLIDE(700, 70, 27) },
  [SFX_KICK] = { SQ1, 0, 13, 8, 90, SLIDE(90, 220, 8), .n_vol = 8, .n_len = SEC256(0.06), .n_freq = NOISE(6, 1) },
  [SFX_LAUNCH] = { WAVE, TRIANGLE, 15, 9, 220, SLIDE(220, 60, 9), .n_vol = 10, .n_len = SEC256(0.18), .n_freq = NOISE(6, 1) },
  [SFX_DRAIN] = { WAVE, TRIANGLE, 15, 42, 440, SLIDE(440, 70, 42) },
  [SFX_MISSION] = { SQ2, 0, 10, 6, .tune = t_mission, .step = 6 },
  [SFX_RECORD] = { SQ2, 0, 10, 6, .tune = t_record, .step = 5 },
  [SFX_OVER] = { WAVE, TRIANGLE, 15, 13, .tune = t_over, .step = 15 },
  [SFX_START] = { SQ2, 0, 11, 6, .tune = t_start, .step = 6 },
  [SFX_GO] = { SQ2, 0, 11, 7, .tune = t_go, .step = 7 },
  [SFX_TICK] = { WAVE, SINE, 11, 2, 1000, 65536 },
  [SFX_OK] = { SQ2, 0, 9, 4, .tune = t_ok, .step = 4 },
};

static struct { const Sound *s; int t, len, note; u32 f; } voices[TONES];   // f: Q8 Hz
static u16 shapes[SHAPES][8];
static int loaded_shape = -1;

static u16 tone_reg(int ch, u32 f) {
  u32 n = (ch == WAVE ? 65536u << 8 : 131072u << 8) / f;        // the wave channel plays 32 samples per period
  return n > 2047 ? 1 : 2048 - n;
}

static void silence(int ch) {
  if (ch == SQ1) { SQ1_ENV = 0; SQ1_FREQ = 0x8000; }
  else if (ch == SQ2) { SQ2_ENV = 0; SQ2_FREQ = 0x8000; }
  else WAVE_VOL = 0;
}

static void start_tone(int ch, const Sound *s, u32 f, int len) {
  voices[ch].f = f << 8;
  voices[ch].len = len;
  voices[ch].t = 0;
  u16 reg = tone_reg(ch, f << 8) | 0x8000;
  if (ch == WAVE) {
    if (loaded_shape != s->shape) {
      loaded_shape = s->shape;
      WAVE_ON = 0x40;                           // play bank 1, so that writes go to bank 0
      for (int i = 0; i < 8; i++) WAVE_RAM[i] = shapes[s->shape][i];
    }
    WAVE_ON = 0x80;
    WAVE_VOL = s->vol > 12 ? 1 << 13 : 1 << 15; // full or 75 %
    WAVE_FREQ = reg;
    return;
  }
  // Hardware envelope: one step down every n / 64 s, reaching zero at about the end of the tone.
  int n = (len * 64 + s->vol * 30) / (s->vol * 60);
  if (n < 1) n = 1;
  if (n > 7) n = 7;
  u16 env = s->vol << 12 | n << 8 | 2 << 6;     // 50 % duty
  if (ch == SQ1) { SQ1_SWEEP = 0; SQ1_ENV = env; SQ1_FREQ = reg; }
  else { SQ2_ENV = env; SQ2_FREQ = reg; }
}

static void start_note(int ch) {
  const Sound *s = voices[ch].s;
  int i = voices[ch].note, last = !s->tune[i + 1];
  start_tone(ch, s, s->tune[i], last ? s->frames * 5 / 2 : s->frames);
}

void sound_play(Sfx id) {
  const Sound *s = &sounds[id];
  if (s->frames) {
    voices[s->ch].s = s;
    voices[s->ch].note = 0;
    if (s->tune) start_note(s->ch);
    else start_tone(s->ch, s, s->f, s->frames);
  }
  if (s->n_vol) {
    NOISE_ENV = s->n_vol << 12 | 1 << 8 | (64 - s->n_len);
    NOISE_FREQ = 0x8000 | 0x4000 | s->n_freq;
  }
}

void sound_update(void) {
  for (int ch = 0; ch < TONES; ch++) {
    const Sound *s = voices[ch].s;
    if (!s) continue;
    int t = ++voices[ch].t, len = voices[ch].len;
    if (s->tune && s->tune[voices[ch].note + 1]) {
      if (t >= s->step) { voices[ch].note++; start_note(ch); }
      else if (t == len) silence(ch);
      continue;
    }
    if (t >= len) { silence(ch); voices[ch].s = 0; continue; }
    if (!s->tune && s->slide != 65536) {
      voices[ch].f = (u32)(((u64)voices[ch].f * (u32)s->slide) >> 16);
      u16 reg = tone_reg(ch, voices[ch].f);     // no restart bit: slides without a click
      if (ch == SQ1) SQ1_FREQ = reg;
      else if (ch == SQ2) SQ2_FREQ = reg;
      else WAVE_FREQ = reg;
    }
    if (ch == WAVE) {                           // no envelope here: fade in four steps
      int left = (len - t) * 4 / len;
      if (s->vol <= 12 && left > 2) left = 2;
      WAVE_VOL = left == 3 ? 1 << 13 : left == 2 ? 1 << 15 : left == 1 ? 2 << 13 : 3 << 13;
    }
  }
}

void sound_stop(void) {
  for (int ch = 0; ch < TONES; ch++) { voices[ch].s = 0; silence(ch); }
  NOISE_ENV = 0; NOISE_FREQ = 0x8000;
}

void sound_volume(int v) { SOUNDCNT_L = 0xff00 | v << 4 | v; }  // all channels on both sides

void sound_init(void) {
  static const u8 sine[32] = { 8, 9, 11, 12, 13, 14, 15, 15, 15, 15, 15, 14, 13, 12, 11, 9,
                               8, 6, 4, 3, 2, 1, 0, 0, 0, 0, 0, 1, 2, 3, 4, 6 };
  for (int k = 0; k < SHAPES; k++)
    for (int i = 0; i < 32; i++) {
      int v = k == TRIANGLE ? (i < 16 ? i : 31 - i) : k == SINE ? sine[i] : i >> 1;
      int nibble = (i & 3) ^ 1;                 // high nibble of each byte plays first
      shapes[k][i >> 2] |= v << (nibble * 4);
    }
  SOUNDCNT_X = 0x80;
  sound_volume(7);
  SOUNDCNT_H = 2;                               // full volume for the built-in channels
  sound_stop();
}
