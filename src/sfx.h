/* Sound effects: sampled, mixed in software, several at a time. */
#ifndef SFX_H
#define SFX_H
#include "gba.h"
#include "music.h"

enum {
    SFX_BRICK,        /* param: combo step, raises the pitch */
    SFX_PADDLE,
    SFX_WALL,
    SFX_HARD,         /* armoured brick took a hit */
    SFX_GOLD,         /* unbreakable brick */
    SFX_EXPLODE,
    SFX_SHOT,
    SFX_LAUNCH,
    SFX_CATCH,
    SFX_SHIELD,
    SFX_LOST,
    SFX_GOOD,         /* generic good capsule */
    SFX_BAD,          /* generic bad capsule */
    SFX_EXPAND,
    SFX_SHRINK,
    SFX_MULTI,
    SFX_LIFE,
    SFX_POWER,        /* breaker / blast ball armed */
    SFX_TICK,         /* param: pitch step (bricks building in) */
    SFX_START,
    SFX_CLEAR,
    SFX_GAMEOVER,
    SFX_WIN,
    SFX_MOVE,
    SFX_SELECT,
    SFX_PAUSE,
    SFX_PORTAL,
    SFX_MIRROR,
    SFX_REGEN,
    SFX_SHIELDED,     /* hit on a brick protected by a generator */
    SFX_SPLIT,
    SFX_CARD,         /* param: pitch step (mutators being dealt) */
    SFX_SYNERGY,
    SFX_COMBO,        /* param: pitch step */
    SFX_GEN_DOWN,     /* shield generator destroyed */
    SFX_SLOWMO,
    SFX_FINALE,       /* the last brick of a stage */
    SFX_SNIPE,        /* a sniper block fires */
    SFX_COUNT
};

void sfx_init(void);
void sfx_update(void);                 /* once per frame */
void sfx_play(int id, int param);
void sfx_stop_all(void);

void music_play(int track);            /* a MUS_ constant; -1 fades the music out */
void music_volume(int percent);
void music_speed(int percent);         /* 100 = normal; lower drags it down in pitch too */
void music_enable(int on);

#endif
