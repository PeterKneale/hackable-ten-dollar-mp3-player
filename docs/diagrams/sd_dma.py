# SPDX-License-Identifier: CC-BY-SA-4.0
"""One 512-byte block through the SD host's descriptor DMA (lib/sd.c xfer)."""
from manim import Scene, VGroup, Rectangle, Line, DashedLine, BackgroundRectangle
from common import *


class SdDma(Scene):
    def construct(self):
        t = title("SD card: one block by DMA")
        self.add(t)
        lanes = ["CPU (sd.c)", "SD host + DMA", "SD card"]
        X = [-4.6, 0.2, 4.8]
        heads = VGroup(*[box(n, c, 3.3) for n, c in zip(lanes, [OURS, HW, ROM])])
        for h, x in zip(heads, X):
            h.move_to([x, 2.55, 0])
        lines = VGroup(*[DashedLine([x, 2.1, 0], [x, -3.4, 0], color=MUTED, dash_length=0.1)
                         for x in X])

        steps = [
            (0, 1, "descriptor: flags, 512, buffer, next", OURS),
            (0, 1, "CMD17 read or CMD24 write, block number", OURS),
            (1, 2, "command", HW),
            (2, 1, "R1 response", ROM),
            (0, 1, "set the descriptor's OWN bit, start", OURS),
            (2, 1, "512 bytes: the DMA writes them to RAM", DATA),
            (1, 0, "data done, DMA done (the CPU polls)", HW),
        ]
        g = VGroup()
        y = 1.55
        for a, b, text, col in steps:
            ar = arrow([X[a], y, 0], [X[b], y, 0], color=col, buff=0.05)
            g.add(ar, label(text, 16).next_to(ar, UP, buff=0.06))
            y -= 0.74
        wr = note("after a write: CMD13 every 100 us until the card\nreports ready (it is busy programming flash)",
                  size=15, color=WARN).move_to([0.2, -3.75, 0])
        wr = VGroup(BackgroundRectangle(wr, color="#FFFFFF", fill_opacity=1, buff=0.1), wr)
        whole = VGroup(heads, lines, g, wr)
        place(whole, t)
        self.add(whole)
