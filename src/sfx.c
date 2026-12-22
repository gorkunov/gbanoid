/* Sound: a software mixer. Every effect is a PCM sample synthesised at build
 * time by tools/synth.py; up to eight play at once over one looping music
 * track (tools/music.py), mixed into one frame of audio (304 samples) per
 * video frame and fed to the Direct Sound FIFO by DMA 1. The vblank interrupt
 * in crt0.s swaps the two frame buffers. */
#include "sfx.h"
#include "snd.h"

_Static_assert(SFX_COUNT == SND_COUNT, "sfx.h and tools/synth.py disagree");

#define FRAME 304                 /* samples per video frame at SND_RATE */
#define VOICES 8
#define HOT __attribute__((section(".iwram.text"), target("arm"), noinline))

typedef struct {
    const s8 *data;               /* 0 = free */
    u32 pos, end, step;           /* 20.12 fixed point */
    u8 id, priority;
    u16 age;
} Voice;

static Voice voices[VOICES];
static s8 frames[2][FRAME] __attribute__((aligned(4)));
static s32 acc[FRAME];             /* the mix, 64 times full scale */
static u8 started[SFX_COUNT];     /* the tick each sound last started on */
static u8 tick;

/* Read by the interrupt handler: the buffer to play from the next vblank
 * (0 = sound off), and the value that turns one buffer address into the other. */
/* music: one looping stream with its own volume (0-64) and speed */
#define MUS_FULL 30
static const s8 *mus;             /* 0 = silent */
static u32 mus_pos, mus_end, mus_step = 4096, mus_want_step = 4096;      /* 20.12 fixed point */
static int mus_vol, mus_want_vol = MUS_FULL, mus_track = -1, mus_next = -1, mus_on = 1;

s8 *volatile snd_next;
u32 snd_flip;

/* pitch steps of the brick sound as a combo builds: a major pentatonic scale */
static const u8 combo_scale[] = { 0, 2, 4, 7, 9, 12, 14, 16, 19, 21, 24 };

HOT static void mix(s8 *out) {
    int live = 0;
    if (mus && mus_vol) {                         /* the music goes down first */
        const s8 *d = mus;
        u32 pos = mus_pos, end = mus_end, step = mus_step;
        int vol = mus_vol;
        for (int i = 0; i < FRAME; i++) {
            acc[i] = d[pos >> 12] * vol;
            pos += step;
            if (pos >= end) pos -= end;
        }
        mus_pos = pos;
        live = 1;
    } else {
        for (int i = 0; i < FRAME; i++) acc[i] = 0;
    }
    for (int v = 0; v < VOICES; v++) {
        Voice *vc = &voices[v];
        const s8 *d = vc->data;
        if (!d) continue;
        u32 pos = vc->pos, end = vc->end, step = vc->step;
        int i = 0;
        if (step == 4096) {                       /* the usual case: no resampling */
            const s8 *p = d + (pos >> 12);
            int count = (end - pos) >> 12;
            if (count > FRAME) count = FRAME;
            for (; i < count; i++) acc[i] += p[i] << 6;
            pos += (u32)count << 12;
        } else {
            for (; i < FRAME && pos < end; i++, pos += step) acc[i] += d[pos >> 12] << 6;
        }
        vc->pos = pos;
        if (vc->age < 0xFFFF) vc->age++;
        if (pos >= end) vc->data = 0;
        live = 1;
    }
    if (!live) {
        for (int i = 0; i < FRAME; i++) out[i] = 0;
        return;
    }
    for (int i = 0; i < FRAME; i++) {
        int s = (acc[i] * 3) >> 8;                /* headroom for a few voices at once */
        if (s > 127) s = 127;
        if (s < -128) s = -128;
        out[i] = s;
    }
}

void sfx_init(void) {
    for (int v = 0; v < VOICES; v++) voices[v].data = 0;
    for (int i = 0; i < FRAME; i++) frames[0][i] = frames[1][i] = 0;
    snd_flip = (u32)frames[0] ^ (u32)frames[1];

    REG_SOUNDCNT_X = 0x0080;                      /* master enable, must come first */
    REG_SOUNDCNT_L = 0;                           /* the four tone channels stay off */
    REG_SOUNDCNT_H = 0x0B04;                      /* Direct Sound A: full volume, both sides, timer 0, clear FIFO */

    /* Start a few lines into vblank, so the FIFO's refills (every 16 samples,
     * 19 per frame) never coincide with the buffer swap at the start of vblank. */
    while (REG_VCOUNT != 160) {}
    while (REG_VCOUNT != 166) {}
    REG_DMA1CNT_H = 0;
    REG_DMA1SAD = (u32)frames[0];
    REG_DMA1DAD = (u32)&REG_FIFO_A;
    REG_DMA1CNT_H = 0xB640;                       /* on FIFO request, 32 bit, repeat, fixed destination */
    REG_TM0CNT_L = 65536 - 16777216 / SND_RATE;
    REG_TM0CNT_H = 0x0080;
    snd_next = frames[1];
}

/* Once per frame, right after vblank: fill the buffer that plays next. */
void sfx_update(void) {
    tick++;
    /* music: fade out, change track, fade in; glide to the wanted speed */
    int want = (mus_next == mus_track && mus_on) ? mus_want_vol : 0;
    if (mus_vol < want) mus_vol++;
    else if (mus_vol > want) mus_vol = mus_vol > 2 ? mus_vol - 2 : 0;
    if (!mus_vol && mus_next != mus_track) {
        mus_track = mus_next;
        mus = mus_track < 0 ? 0 : mus_data + mus_table[mus_track].offset;
        mus_end = mus_track < 0 ? 0 : mus_table[mus_track].length << 12;
        mus_pos = 0;
    }
    if (mus_step < mus_want_step) mus_step += 64;
    else if (mus_step > mus_want_step) mus_step -= 64;
    mix(snd_next);
}

void sfx_play(int id, int param) {
    const Sound *snd = &snd_table[id];
    int semis = 0;
    if (id == SFX_BRICK) semis = combo_scale[param > 10 ? 10 : param];
    else if (id == SFX_TICK || id == SFX_CARD || id == SFX_COMBO) semis = param > 24 ? 24 : param;

    /* forty balls can ask for the same sound many times a frame: once is enough */
    if (started[id] == tick) return;
    started[id] = tick;

    Voice *pick = 0, *same = 0;
    int copies = 0;
    for (int v = 0; v < VOICES; v++) {
        Voice *vc = &voices[v];
        if (!vc->data) { if (!pick) pick = vc; continue; }
        if (vc->id == id) {
            copies++;
            if (!same || vc->age > same->age) same = vc;
        }
    }
    if (copies >= 2) pick = same;                 /* at most two of a kind: restart the older */
    if (!pick) {                                  /* all busy: take the least important, oldest voice */
        for (int v = 0; v < VOICES; v++) {
            Voice *vc = &voices[v];
            if (!pick || vc->priority < pick->priority ||
                (vc->priority == pick->priority && vc->age > pick->age)) pick = vc;
        }
        if (pick->priority > snd->priority) return;
    }
    pick->data = 0;                               /* never let the mixer see it half set up */
    pick->pos = 0;
    pick->end = snd->length << 12;
    pick->step = snd_pitch[semis];
    pick->id = id;
    pick->priority = snd->priority;
    pick->age = 0;
    pick->data = snd_data + snd->offset;
}

void sfx_stop_all(void) {
    for (int v = 0; v < VOICES; v++) voices[v].data = 0;
}

/* ------------------------------------------------------------------- music */
void music_play(int track) {      /* -1 fades it out */
    mus_next = track;
}

void music_volume(int percent) {  /* glides there */
    mus_want_vol = MUS_FULL * percent / 100;
}

void music_speed(int percent) {   /* glides there; multiples of 1/64 only */
    mus_want_step = (4096 * percent / 100) & ~63;
}

void music_enable(int on) {
    mus_on = on;
}
