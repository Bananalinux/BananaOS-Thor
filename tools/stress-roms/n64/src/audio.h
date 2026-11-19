/* n64stress - software audio: sequencer, 16-voice mixer, ADPCM stream from cart, AI DMA (own code, GPL-3.0) */
#ifndef AUDIO_H
#define AUDIO_H
#include "n64.h"

#define AUDIO_RATE 32000
#define NVOICES 16

void audio_init(void);
void audio_scene(u32 voices, int stream);   /* voices the sequencer may use, streamed voice on/off */
/* mix 'vblanks' worth of samples (deterministic count), queue to the AI; returns the samples made */
u32 audio_tick(u32 vblanks);
void audio_trigger_sfx(u32 kind);           /* explosions etc. on the top voices */
extern s16 *audio_last;                      /* last buffer (stereo interleaved) */
extern u32 audio_last_n, audio_active, audio_ai_full, audio_stream_dmas;
extern s32 audio_vu[NVOICES + 1];
#endif
