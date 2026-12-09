/* SPDX-License-Identifier: GPL-2.0-or-later */
/* 44.1 kHz stereo 16-bit output: codec open (Rockbox audiohw-yp3.c order),
 * DMA channel 2 to the DAC, fed from a ring by the DMA interrupt. */
#ifndef YP3_AUDIO_H
#define YP3_AUDIO_H
#include <stdint.h>

#define AUDIO_RATE 44100u

/* 0 = ok, else (stage << 8) | step: stage 1 shared, 2 PLL, 3 DAC/analog, 4 DMA */
int audio_init(void);
/* Frames the ring can take now */
uint32_t audio_space(void);
/* Frames queued and not yet played */
uint32_t audio_queued(void);
/* Append frames (L,R interleaved int16); n <= audio_space() */
void audio_write(const int16_t *frames, uint32_t n);
/* Start playing if stalled and enough is queued; call after writes */
void audio_kick(void);
void audio_pause(int paused);
/* Drop everything queued and stop the DMA */
void audio_flush(void);
/* Frames the DMA has finished since init */
uint32_t audio_played(void);
/* Speaker amplifier (headphones work without it) */
void audio_amp(int on);
/* Blocking, polled: play frames once with no interrupts (test op) */
int audio_play_blocking(const int16_t *frames, uint32_t n);
void audio_reset_played(void);
/* Test: discard queued audio without playing it */
void audio_drop_all(void);
/* The DMA interrupt (IRQ 62), for the vector table */
void audio_dma_irq(void);
#endif
