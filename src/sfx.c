/* A tiny sequencer for the Game Boy PSG: every effect is one or two tracks,
 * a track is a list of steps on one channel, and a step is a note with an
 * envelope that lasts a number of frames. */
#include "sfx.h"
#include "gen.h"

typedef struct {
    u8 note;      /* MIDI note (0 = rest); for the noise channel: its frequency byte */
    u8 env;       /* volume << 4 | direction << 3 | pace, as in the envelope register */
    u8 duty;      /* 0..3 = 12.5 / 25 / 50 / 75 % */
    u8 sweep;     /* channel 1 sweep register, 0 = none */
    u8 frames;
} Step;

typedef struct {
    u8 channel;   /* 0, 1 = square, 2 = wave, 3 = noise */
    u8 priority;
    u8 count;
    const Step *steps;
} Track;

#define N(a) (sizeof(a) / sizeof((a)[0]))
#define TRACK(ch, prio, steps) { ch, prio, N(steps), steps }

/* note names */
enum { C3 = 48, D3 = 50, E3 = 52, G3 = 55, A3 = 57, B3 = 59,
       C4 = 60, D4 = 62, E4 = 64, F4 = 65, G4 = 67, A4 = 69, B4 = 71,
       C5 = 72, D5 = 74, E5 = 76, F5 = 77, G5 = 79, A5 = 81, B5 = 83,
       C6 = 84, D6 = 86, E6 = 88, G6 = 91, A6 = 93, C7 = 96, D7 = 98, E7 = 100, G7 = 103, C8 = 108 };

/* sweep register: time << 4 | 8 (pitch down) | shift */
#define SWEEP_DOWN(time, shift) ((time) << 4 | 8 | (shift))
#define SWEEP_UP(time, shift) ((time) << 4 | (shift))
/* noise byte: clock shift << 4 | 7-bit mode << 3 | divider */
#define NOISE(shift, div) ((shift) << 4 | (div))
#define NOISE7(shift, div) ((shift) << 4 | 8 | (div))

static const Step s_brick[] = { { C5, 0xB1, 2, 0, 4 }, { C6, 0x61, 1, 0, 4 } };
static const Step s_paddle[] = { { G3, 0xC1, 2, 0, 3 }, { D4, 0x71, 2, 0, 3 } };
static const Step s_wall[] = { { G5, 0x51, 0, 0, 2 } };
static const Step s_hard[] = { { G6, 0xA1, 0, 0, 2 }, { D7, 0x71, 0, 0, 3 } };
static const Step s_hard_n[] = { { NOISE7(1, 1), 0x71, 0, 0, 3 } };
static const Step s_gold[] = { { C7, 0xA1, 0, 0, 2 }, { G7, 0x81, 0, 0, 2 }, { C7, 0x41, 0, 0, 4 } };
static const Step s_explode_n[] = { { NOISE(4, 2), 0xF1, 0, 0, 3 }, { NOISE(6, 1), 0xE2, 0, 0, 8 }, { NOISE(7, 2), 0x93, 0, 0, 16 } };
static const Step s_explode[] = { { C4, 0xD1, 2, SWEEP_DOWN(1, 3), 10 } };
static const Step s_shot[] = { { E6, 0x81, 1, SWEEP_DOWN(1, 3), 6 } };
static const Step s_launch[] = { { C4, 0xA1, 2, SWEEP_UP(1, 4), 9 } };
static const Step s_catch[] = { { E4, 0xF0, 0, 0, 3 }, { A3, 0x80, 0, 0, 3 } };
static const Step s_shield[] = { { C3, 0xF0, 0, 0, 3 }, { C4, 0xF0, 0, 0, 3 }, { G4, 0xF0, 0, 0, 4 }, { C5, 0x80, 0, 0, 6 } };
static const Step s_lost[] = { { C5, 0xF3, 2, SWEEP_DOWN(2, 5), 42 } };
static const Step s_lost_n[] = { { NOISE(5, 3), 0xA3, 0, 0, 30 } };
static const Step s_good[] = { { C5, 0xC2, 2, 0, 4 }, { E5, 0xC2, 2, 0, 4 }, { G5, 0xC2, 2, 0, 4 }, { C6, 0xC2, 2, 0, 9 } };
static const Step s_good2[] = { { 0, 0, 0, 0, 2 }, { E4, 0x82, 1, 0, 4 }, { G4, 0x82, 1, 0, 4 }, { C5, 0x82, 1, 0, 4 }, { E5, 0x82, 1, 0, 8 } };
static const Step s_bad[] = { { B4, 0xD2, 0, 0, 6 }, { F4, 0xD2, 0, 0, 6 }, { B3, 0xD3, 0, 0, 14 } };
static const Step s_bad2[] = { { F4, 0x92, 0, 0, 6 }, { B3, 0x92, 0, 0, 6 }, { F4 - 12, 0x93, 0, 0, 14 } };
static const Step s_expand[] = { { C4, 0xC2, 2, SWEEP_UP(2, 4), 14 }, { C6, 0xA1, 2, 0, 6 } };
static const Step s_shrink[] = { { C6, 0xC2, 0, SWEEP_DOWN(2, 4), 16 }, { C4, 0x91, 0, 0, 6 } };
static const Step s_multi[] = { { E5, 0xC1, 2, 0, 3 }, { 0, 0, 0, 0, 1 }, { G5, 0xC1, 2, 0, 3 }, { 0, 0, 0, 0, 1 }, { C6, 0xC1, 2, 0, 3 }, { 0, 0, 0, 0, 1 }, { E6, 0xC2, 2, 0, 8 } };
static const Step s_life[] = { { G5, 0xD2, 2, 0, 5 }, { C6, 0xD2, 2, 0, 5 }, { E6, 0xD2, 2, 0, 5 }, { G6, 0xD2, 2, 0, 5 }, { E6, 0xD2, 2, 0, 5 }, { G6, 0xD3, 2, 0, 16 } };
static const Step s_life2[] = { { E5, 0x92, 1, 0, 5 }, { G5, 0x92, 1, 0, 5 }, { C6, 0x92, 1, 0, 5 }, { E6, 0x92, 1, 0, 5 }, { C6, 0x92, 1, 0, 5 }, { E6, 0x93, 1, 0, 16 } };
static const Step s_power[] = { { C4, 0xD2, 3, SWEEP_UP(1, 3), 8 }, { G5, 0xC1, 3, 0, 3 }, { C6, 0xC1, 3, 0, 3 }, { G6, 0xC2, 3, 0, 8 } };
static const Step s_power_n[] = { { NOISE(3, 1), 0x82, 0, 0, 10 } };
static const Step s_tick[] = { { C5, 0x61, 1, 0, 2 } };
static const Step s_start[] = { { G4, 0xC2, 2, 0, 6 }, { C5, 0xC2, 2, 0, 6 }, { E5, 0xC2, 2, 0, 6 }, { G5, 0xC2, 2, 0, 6 }, { 0, 0, 0, 0, 3 }, { G5, 0xC2, 2, 0, 5 }, { C6, 0xD3, 2, 0, 20 } };
static const Step s_start2[] = { { E4, 0x82, 1, 0, 6 }, { G4, 0x82, 1, 0, 6 }, { C5, 0x82, 1, 0, 6 }, { E5, 0x82, 1, 0, 6 }, { 0, 0, 0, 0, 3 }, { E5, 0x82, 1, 0, 5 }, { G5, 0x93, 1, 0, 20 } };
static const Step s_clear[] = { { C5, 0xD2, 2, 0, 5 }, { E5, 0xD2, 2, 0, 5 }, { G5, 0xD2, 2, 0, 5 }, { C6, 0xD2, 2, 0, 5 }, { E6, 0xD2, 2, 0, 5 }, { G6, 0xD2, 2, 0, 5 }, { C7, 0xD2, 2, 0, 10 }, { G6, 0xC2, 2, 0, 5 }, { C7, 0xD4, 2, 0, 30 } };
static const Step s_clear2[] = { { E4, 0x92, 1, 0, 5 }, { G4, 0x92, 1, 0, 5 }, { C5, 0x92, 1, 0, 5 }, { E5, 0x92, 1, 0, 5 }, { G5, 0x92, 1, 0, 5 }, { C6, 0x92, 1, 0, 5 }, { E6, 0x92, 1, 0, 10 }, { D6, 0x92, 1, 0, 5 }, { E6, 0x94, 1, 0, 30 } };
static const Step s_over[] = { { G4, 0xD3, 2, 0, 14 }, { E4, 0xD3, 2, 0, 14 }, { C4, 0xD3, 2, 0, 14 }, { A3, 0xD3, 2, 0, 14 }, { G3, 0xD5, 2, 0, 46 } };
static const Step s_over2[] = { { E4, 0x93, 0, 0, 14 }, { C4, 0x93, 0, 0, 14 }, { A3, 0x93, 0, 0, 14 }, { E3, 0x93, 0, 0, 14 }, { D3, 0x95, 0, 0, 46 } };
static const Step s_win[] = { { C5, 0xD2, 2, 0, 8 }, { C5, 0xD2, 2, 0, 4 }, { C5, 0xD2, 2, 0, 4 }, { E5, 0xD2, 2, 0, 8 }, { G5, 0xD2, 2, 0, 8 }, { C6, 0xD2, 2, 0, 12 }, { A5, 0xD2, 2, 0, 6 }, { B5, 0xD2, 2, 0, 6 }, { C6, 0xD2, 2, 0, 8 }, { E6, 0xD2, 2, 0, 8 }, { G6, 0xD2, 2, 0, 8 }, { C7, 0xD5, 2, 0, 50 } };
static const Step s_win2[] = { { E4, 0x92, 1, 0, 8 }, { E4, 0x92, 1, 0, 4 }, { E4, 0x92, 1, 0, 4 }, { G4, 0x92, 1, 0, 8 }, { C5, 0x92, 1, 0, 8 }, { E5, 0x92, 1, 0, 12 }, { F5, 0x92, 1, 0, 6 }, { G5, 0x92, 1, 0, 6 }, { G5, 0x92, 1, 0, 8 }, { C6, 0x92, 1, 0, 8 }, { E6, 0x92, 1, 0, 8 }, { G6, 0x95, 1, 0, 50 } };
static const Step s_move[] = { { C6, 0x61, 1, 0, 2 } };
static const Step s_select[] = { { C5, 0xA1, 2, 0, 3 }, { G5, 0xA1, 2, 0, 3 }, { C6, 0xA2, 2, 0, 7 } };
static const Step s_pause[] = { { E5, 0xA1, 2, 0, 4 }, { A4, 0xA1, 2, 0, 4 }, { E5, 0xA1, 2, 0, 4 }, { A4, 0xA2, 2, 0, 8 } };

static const Step s_portal[] = { { C6, 0x91, 1, SWEEP_DOWN(1, 2), 5 }, { C4, 0xA1, 1, SWEEP_UP(1, 2), 7 } };
static const Step s_mirror[] = { { E7, 0x91, 1, 0, 2 }, { C8, 0x61, 1, 0, 3 } };
static const Step s_regen[] = { { G4, 0xF0, 0, 0, 2 }, { C5, 0xF0, 0, 0, 2 }, { E5, 0x80, 0, 0, 3 } };
static const Step s_shielded[] = { { C3, 0xC1, 3, 0, 3 }, { G6, 0x51, 0, 0, 3 } };
static const Step s_split[] = { { G5, 0x91, 1, 0, 2 }, { D6, 0x71, 1, 0, 2 } };
static const Step s_card[] = { { G4, 0xB2, 2, 0, 3 }, { D5, 0x92, 2, 0, 6 } };
static const Step s_synergy[] = { { C5, 0xD2, 2, 0, 4 }, { G5, 0xD2, 2, 0, 4 }, { C6, 0xD2, 2, 0, 4 }, { E6, 0xD2, 2, 0, 4 }, { G6, 0xD3, 2, 0, 14 } };
static const Step s_synergy2[] = { { E4, 0x92, 1, 0, 4 }, { C5, 0x92, 1, 0, 4 }, { E5, 0x92, 1, 0, 4 }, { G5, 0x92, 1, 0, 4 }, { C6, 0x93, 1, 0, 14 } };
static const Step s_combo[] = { { C5, 0xA1, 1, 0, 3 }, { G5, 0xA1, 1, 0, 3 }, { C6, 0xA2, 1, 0, 6 } };
static const Step s_gen_down[] = { { C6, 0xD2, 2, SWEEP_DOWN(2, 3), 18 } };
static const Step s_gen_down_n[] = { { NOISE(3, 2), 0xC2, 0, 0, 12 } };

static const Track none = { 0, 0, 0, 0 };
static const Track tracks[SFX_COUNT][2] = {
    [SFX_BRICK]    = { TRACK(0, 2, s_brick), none },
    [SFX_PADDLE]   = { TRACK(1, 2, s_paddle), none },
    [SFX_WALL]     = { TRACK(1, 1, s_wall), none },
    [SFX_HARD]     = { TRACK(1, 2, s_hard), TRACK(3, 1, s_hard_n) },
    [SFX_GOLD]     = { TRACK(1, 2, s_gold), none },
    [SFX_EXPLODE]  = { TRACK(3, 3, s_explode_n), TRACK(1, 3, s_explode) },
    [SFX_SHOT]     = { TRACK(1, 2, s_shot), none },
    [SFX_LAUNCH]   = { TRACK(0, 2, s_launch), none },
    [SFX_CATCH]    = { TRACK(2, 2, s_catch), none },
    [SFX_SHIELD]   = { TRACK(2, 3, s_shield), none },
    [SFX_LOST]     = { TRACK(0, 6, s_lost), TRACK(3, 4, s_lost_n) },
    [SFX_GOOD]     = { TRACK(0, 4, s_good), TRACK(1, 4, s_good2) },
    [SFX_BAD]      = { TRACK(0, 4, s_bad), TRACK(1, 4, s_bad2) },
    [SFX_EXPAND]   = { TRACK(0, 4, s_expand), none },
    [SFX_SHRINK]   = { TRACK(0, 4, s_shrink), none },
    [SFX_MULTI]    = { TRACK(0, 4, s_multi), none },
    [SFX_LIFE]     = { TRACK(0, 5, s_life), TRACK(1, 5, s_life2) },
    [SFX_POWER]    = { TRACK(0, 4, s_power), TRACK(3, 2, s_power_n) },
    [SFX_TICK]     = { TRACK(2, 1, s_tick), none },
    [SFX_START]    = { TRACK(0, 6, s_start), TRACK(1, 6, s_start2) },
    [SFX_CLEAR]    = { TRACK(0, 7, s_clear), TRACK(1, 7, s_clear2) },
    [SFX_GAMEOVER] = { TRACK(0, 7, s_over), TRACK(1, 7, s_over2) },
    [SFX_WIN]      = { TRACK(0, 7, s_win), TRACK(1, 7, s_win2) },
    [SFX_MOVE]     = { TRACK(1, 1, s_move), none },
    [SFX_SELECT]   = { TRACK(0, 3, s_select), none },
    [SFX_PAUSE]    = { TRACK(0, 8, s_pause), none },
    [SFX_PORTAL]   = { TRACK(1, 3, s_portal), none },
    [SFX_MIRROR]   = { TRACK(1, 2, s_mirror), none },
    [SFX_REGEN]    = { TRACK(2, 2, s_regen), none },
    [SFX_SHIELDED] = { TRACK(1, 2, s_shielded), none },
    [SFX_SPLIT]    = { TRACK(1, 2, s_split), none },
    [SFX_CARD]     = { TRACK(1, 5, s_card), none },
    [SFX_SYNERGY]  = { TRACK(0, 7, s_synergy), TRACK(1, 7, s_synergy2) },
    [SFX_COMBO]    = { TRACK(1, 3, s_combo), none },
    [SFX_GEN_DOWN] = { TRACK(1, 4, s_gen_down), TRACK(3, 3, s_gen_down_n) },
};

/* The brick chime climbs a major pentatonic scale as the combo grows. */
static const u8 combo_scale[] = { 0, 2, 4, 7, 9, 12, 14, 16, 19, 21, 24 };

static struct {
    const Track *track;
    u8 step, timer, transpose;
} chan[4];

static void silence(int ch) {
    switch (ch) {
    case 0: REG_SOUND1CNT_H = 0; REG_SOUND1CNT_X = 0x8000; break;
    case 1: REG_SOUND2CNT_L = 0; REG_SOUND2CNT_H = 0x8000; break;
    case 2: REG_SOUND3CNT_H = 0; break;
    case 3: REG_SOUND4CNT_L = 0; REG_SOUND4CNT_H = 0x8000; break;
    }
}

static void start_step(int ch) {
    const Step *s = &chan[ch].track->steps[chan[ch].step];
    chan[ch].timer = s->frames;
    if (s->env == 0 || (ch != 3 && s->note == 0)) {
        silence(ch);
        return;
    }
    int note = s->note + chan[ch].transpose - NOTE_BASE;
    if (note > 73) note = 73;
    u16 freq = ch == 3 ? 0 : note_reg[note];
    switch (ch) {
    case 0:
        REG_SOUND1CNT_L = s->sweep ? s->sweep : 0x0008;
        REG_SOUND1CNT_H = s->duty << 6 | s->env << 8;
        REG_SOUND1CNT_X = 0x8000 | freq;
        break;
    case 1:
        REG_SOUND2CNT_L = s->duty << 6 | s->env << 8;
        REG_SOUND2CNT_H = 0x8000 | freq;
        break;
    case 2:
        REG_SOUND3CNT_H = (s->env >> 4) >= 12 ? 0x2000 : 0x4000;   /* 100% or 50% */
        REG_SOUND3CNT_X = 0x8000 | freq;
        break;
    case 3:
        REG_SOUND4CNT_L = s->env << 8;
        REG_SOUND4CNT_H = 0x8000 | s->note;
        break;
    }
}

void sfx_init(void) {
    REG_SOUNDCNT_X = 0x0080;          /* master enable, must come first */
    REG_SOUNDCNT_L = 0xFF77;          /* all four channels, both sides, full volume */
    REG_SOUNDCNT_H = 0x0002;          /* PSG at 100% */
    /* Wave channel: two cycles of a soft triangle, so it shares the note table
     * with the square channels. Writes land in the bank that is not selected,
     * so select bank 1, fill bank 0, then play from bank 0. */
    REG_SOUND3CNT_L = 0x0040;
    REG_WAVE_RAM(0) = 0xCE8A4602;
    REG_WAVE_RAM(1) = 0x3175B9FD;
    REG_WAVE_RAM(2) = 0xCE8A4602;
    REG_WAVE_RAM(3) = 0x3175B9FD;
    REG_SOUND3CNT_L = 0x0080;
    for (int i = 0; i < 4; i++) chan[i].track = 0;
}

void sfx_stop_all(void) {
    for (int i = 0; i < 4; i++) {
        chan[i].track = 0;
        silence(i);
    }
}

void sfx_play(int id, int param) {
    int transpose = 0;
    if (id == SFX_BRICK) {
        if (param > 10) param = 10;
        transpose = combo_scale[param];
    } else if (id == SFX_TICK || id == SFX_CARD || id == SFX_COMBO) {
        transpose = param;
    }
    for (int t = 0; t < 2; t++) {
        const Track *tr = &tracks[id][t];
        if (!tr->count) continue;
        int ch = tr->channel;
        if (chan[ch].track && chan[ch].track->priority > tr->priority) continue;
        chan[ch].track = tr;
        chan[ch].step = 0;
        chan[ch].transpose = transpose;
        start_step(ch);
    }
}

void sfx_update(void) {
    for (int ch = 0; ch < 4; ch++) {
        if (!chan[ch].track) continue;
        if (--chan[ch].timer) continue;
        if (++chan[ch].step < chan[ch].track->count) {
            start_step(ch);
        } else {
            chan[ch].track = 0;
            silence(ch);
        }
    }
}
