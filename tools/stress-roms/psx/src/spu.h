/* psxstress - SPU + sequencer + streamed voices. GPL-3.0. */
#ifndef SPU_H
#define SPU_H
#include "psx.h"

void spu_init(void);
void spu_upload(u32 addr, const void *src, u32 bytes);
void spu_scene_load(int scene);
void seq_start(int tracks, int tempo_frames);
void seq_tick(void);
u32 seq_hash(void);
int seq_gate(int track);
int seq_note(int track);
void stream_start(void);
void stream_tick(void);
void stream_stop(void);

#endif
