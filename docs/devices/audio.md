---
title: "12. Audio"
parent: "Part 3: The devices"
nav_order: 6
---

# 12. Audio

{: .summary }
> How compressed music becomes sound: decode MP3 frames, convert the sample rate, scale the
> volume, queue the samples in a ring buffer and let DMA feed the codec while the CPU does
> other work. Key fact: the audio hardware never waits; if the ring runs dry, you hear it.

![MP3 pipeline from SD card to speaker]({{ '/assets/diagrams/mp3-pipeline.png' | relative_url }})

## Samples and the codec

Digital audio is a stream of **samples**: numbers giving the speaker position, here 16 bits
signed, 44,100 times a second per channel. One left-right pair is a **frame**, 4 bytes. The
**codec** (a DAC with amplifiers, on the SL6801 chip itself) turns each frame into two voltages
at a steady rate set by its own clock, a PLL tuned for 44.1 kHz.

That steady rate is the whole difficulty. The codec takes a frame every 22.7 µs whether or not
the software is ready. Late data is not delayed sound; it is a click or a burst of noise.

## DMA and a ring buffer

Feeding 176,400 bytes a second by hand would keep the CPU busy all the time. A **DMA
controller** copies memory to the codec by itself: give it an address and a length, and it raises
an interrupt when it finishes.

[`player/audio.c`]({{ site.repo }}/player/audio.c) keeps a ring of 12,288 frames (278 ms) and
plays it in **chunks** of 1,024 frames (23 ms, 4 KiB):

```c
#define RING_FRAMES     12288u
#define CHUNK_FRAMES    1024u
static uint32_t ring[RING_FRAMES];
static uint32_t rd, wr;          /* frames read and written; free-running */
```

- The decoder writes frames at `wr`.
- The DMA plays one chunk starting at `rd`.
- When a chunk finishes, the interrupt (IRQ 62) moves `rd` on and starts the next chunk.

```c
void audio_dma_irq(void)
{
    uint32_t s = REG(DMA_STATUS);
    if (s)
        REG(DMA_STATUS) = s;             /* acknowledge */
    if (!playing_len || !(s & DMA_STATUS_COMPLETE))
        return;
    REG(DMA_CONTROL) &= ~DMA_CONTROL_ENABLE;
    rd += playing_len;
    played += playing_len;
    start_next();                        /* the next chunk, if one is queued */
}
```

`rd` and `wr` count frames forever and are reduced modulo the ring size only when used, so
`wr - rd` is always the number of frames queued, even after they wrap.

The ring is 278 ms deep. That is how long the main loop may be busy elsewhere (redrawing the
screen, reading a slow SD block) before the music stops.

![Ring buffer: decoder writes ahead, DMA plays 1,024-frame chunks]({{ '/assets/diagrams/audio-ring.gif' | relative_url }})

## Worked bug: noise twice a second

After skipping to the next track, the player sometimes made a loud burst of noise several times
a second, until the song ended.

The cause was in how the ring was flushed on a track change: it set `rd = wr`, discarding what
was queued. That left `rd` wherever the old track had stopped, usually not on a chunk boundary.
A chunk is always 1,024 frames long and the DMA does not wrap, so once each lap of the ring a
chunk started near the end and ran **past the end of the ring** into whatever memory followed:
a burst of noise once per lap of the ring.

The fix is one line and a comment:

```c
/* Back to 0, not rd = wr: chunks must start on a CHUNK_FRAMES boundary
 * or one in each lap of the ring runs past its end into other memory. */
rd = wr = 0;
```

`start_next()` now also refuses to start a chunk that would cross the end. The lesson: when
hardware moves fixed-size blocks, every block must fit; check the boundary case explicitly.

## Decoding MP3

The player uses [minimp3](https://github.com/lieff/minimp3), a public-domain decoder in a single
header. It needs no heap and no files: give it bytes and it returns up to 1,152 samples per
channel per frame.

```c
int samples = mp3dec_decode_frame(&dec, inbuf + in_pos, in_len - in_pos, pcm, &info);
in_pos += info.frame_bytes;     /* how much input it used */
```

The engine ([`player/playback.c`]({{ site.repo }}/player/playback.c)) keeps 16 KiB of file data
in `inbuf` and refills it from the SD card when less than 2 KiB is left (more than the largest MP3
frame). minimp3 keeps about 16 KiB of working space on the stack, which is why the player's stack
is 32 KiB.

{: .measured }
> Decoding a 44.1 kHz stereo MP3 takes 29% of real time on one core. Each main-loop pass decodes
> up to three frames while the ring has room for 4,096 more.

## Converting the sample rate

The codec runs at 44.1 kHz only. MP3s can be 32 or 48 kHz (or 16, 22.05 or 24 kHz). The engine
converts them by **linear interpolation**: for each output frame it works out the matching
position in the input, as a 16.16 fixed-point number, and blends the two nearest input samples.

```c
rs_step = (track.hz << 16) / AUDIO_RATE;          /* input frames per output frame */
...
uint32_t i = rs_phase >> 16, f = rs_phase & 0xffff;
out = a + (((b - a) * f) >> 16);                   /* a, b: input samples i-1, i */
rs_phase += rs_step;
```

Linear interpolation lets some aliasing through. On a tiny speaker it is fine, and it costs a
multiply per sample. A better filter is a good exercise.

## Volume in fixed point

Volume is a gain applied to every sample. The CPU has an FPU, but integers are simpler: gains
are **Q15** numbers (32768 = 1.0), one per 2 dB step, from -8 dB at the top (the level Rockbox
caps this speaker at) down to -38 dB, plus mute.

```c
static const uint16_t gains[16] = {13045, 10362, 8231, 6538, 5193, 4125, ...};
static int16_t scale(int32_t s, int32_t g) { return (int16_t)((s * g) >> 15); }
```

Each step is 10<sup>-2/20</sup> = 0.794 times the one above. The player starts at volume 5,
-30 dB, so the first sound is quiet.

## The speaker amplifier

The codec drives the headphone socket directly. The speaker has its own amplifier chip, switched
on and off by a pad (GPIO 1.30). The player turns it off when paused or stopped, which also
stops it hissing.

{: .exercise }
> 1. Generate a 1 kHz sine with the FPU and play it at each volume step. Measure the levels with
>    a phone app. Are the steps 2 dB?
> 2. Shrink the ring to 4 chunks. When do you hear dropouts? What does that say about the
>    longest thing the main loop does?
> 3. Replace linear interpolation with a 4-tap filter. Compare 32 kHz tracks by ear and by CPU
>    time.
