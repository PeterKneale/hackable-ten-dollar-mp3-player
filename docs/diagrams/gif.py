# SPDX-License-Identifier: CC-BY-SA-4.0
"""mp4 -> small looping GIF (the manim image has PyAV and Pillow, no ffmpeg CLI).

    python3 gif.py in.mp4 out.gif [fps] [width]

Frames are resampled to fps, scaled to width, quantised to one shared
palette, and runs of identical frames are merged into one longer frame."""
import sys

import av
from PIL import Image, ImageChops


def main(src, dst, fps=10, width=800):
    frames, durations = [], []
    step, next_t = 1.0 / fps, 0.0
    with av.open(src) as c:
        for f in c.decode(video=0):
            t = float(f.time)
            if t + 1e-6 < next_t:
                continue
            next_t += step
            img = f.to_image().convert("RGB")
            img = img.resize((width, round(img.height * width / img.width)), Image.LANCZOS)
            if frames and not ImageChops.difference(img, frames[-1]).getbbox():
                durations[-1] += round(1000 * step)
                continue
            frames.append(img)
            durations.append(round(1000 * step))
    durations[-1] += 2000                      # hold the final picture before looping
    palette = frames[-1].quantize(colors=64, method=Image.Quantize.MEDIANCUT)
    out = [f.quantize(palette=palette, dither=Image.Dither.NONE) for f in frames]
    out[0].save(dst, save_all=True, append_images=out[1:], duration=durations, loop=0,
                optimize=True, disposal=1)


if __name__ == "__main__":
    a = sys.argv[1:]
    main(a[0], a[1], *(int(x) for x in a[2:]))
