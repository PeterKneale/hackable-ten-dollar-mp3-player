# SPDX-License-Identifier: CC-BY-SA-4.0
"""Drawing a rectangle on the GC9106: set a window, then stream pixels."""
from manim import Scene, VGroup, Rectangle, Square
from common import *


def cell(text, colour, w=0.78):
    r = Rectangle(width=w, height=0.6, stroke_color=INK, stroke_width=2,
                  fill_color=colour, fill_opacity=0.3)
    return VGroup(r, label(text, 15, mono=True).move_to(r))


class LcdWrite(Scene):
    def construct(self):
        t = title("LCD: a window, then pixels")
        self.add(t)
        chain = VGroup(box("CPU: lcd.c", OURS), box("LCD controller\n0x40095000", HW, size=SMALL),
                       box("GC9106 panel\n128 x 160", HW, size=SMALL)).arrange(RIGHT, buff=0.9)
        for a, b in zip(chain[:-1], chain[1:]):
            chain.add(arrow(a.get_right(), b.get_left()))

        C, D, P = HW, DATA, OURS
        stream = VGroup(cell("2A", C), *[cell(v, D, 0.6) for v in ("0", "x0", "0", "x1")],
                        cell("2B", C), *[cell(v, D, 0.6) for v in ("0", "y0", "0", "y1")],
                        cell("2C", C), *[cell("px", P, 0.6) for _ in range(4)],
                        label("...", BODY)).arrange(RIGHT, buff=0.05)
        groups = [(0, 4, "CASET: columns x0 to x1"), (5, 9, "RASET: rows y0 to y1"),
                  (10, 14, "RAMWR: w x h pixels")]
        caps = VGroup()
        for a, b, s in groups:
            g = VGroup(*stream[a:b + 1])
            caps.add(note(s, size=15).next_to(g, DOWN, buff=0.15))
        key = VGroup(cell("cmd", C), note("command byte", size=15), cell("data", D),
                     note("data byte", size=15), cell("px", P), note("2 bytes, high first", size=15)
                     ).arrange(RIGHT, buff=0.15)
        sv = VGroup(stream, caps, key).arrange(DOWN, buff=0.3)

        bits = VGroup(*[cell(str(15 - i), c, 0.42) for i, c in
                        enumerate(["#EB5757"] * 5 + [DATA] * 6 + [OURS] * 5)]).arrange(RIGHT, buff=0.03)
        bl = VGroup(note("red, 5 bits", size=15).next_to(VGroup(*bits[0:5]), DOWN, buff=0.12),
                    note("green, 6 bits", size=15).next_to(VGroup(*bits[5:11]), DOWN, buff=0.12),
                    note("blue, 5 bits", size=15).next_to(VGroup(*bits[11:16]), DOWN, buff=0.12))
        rgb = VGroup(label("RGB565: one pixel in 16 bits", SMALL, weight="BOLD"), VGroup(bits, bl)
                     ).arrange(DOWN, buff=0.2)

        # the panel to scale (128 x 160) with a window drawn on it
        s = 0.017
        panel = Rectangle(width=128 * s, height=160 * s, stroke_color=INK, stroke_width=3)
        win = Rectangle(width=80 * s, height=80 * s, stroke_color=OURS, fill_color=OURS,
                        fill_opacity=0.35).move_to(panel.get_corner(UP + LEFT), aligned_edge=UP + LEFT
                                                   ).shift(RIGHT * 24 * s + DOWN * 15 * s)
        wl = note("x 24..103\ny 15..94", size=14).next_to(win, DOWN, buff=0.1)
        pv = VGroup(panel, win, wl)

        lower = VGroup(rgb, pv).arrange(RIGHT, buff=1.2)
        whole = VGroup(chain, sv, lower).arrange(DOWN, buff=0.45)
        place(whole, t)
        self.add(whole)
