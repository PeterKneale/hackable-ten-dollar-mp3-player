# SPDX-License-Identifier: CC-BY-SA-4.0
"""Five keys, three kinds of input (lib/keys.c)."""
from manim import Scene, VGroup, Rectangle, Line, Triangle
from common import *

SCALE = 9.0 / 0xFFF       # ADC counts to scene units


def zone(lo, hi, colour, text):
    r = Rectangle(width=(hi - lo) * SCALE, height=0.6, stroke_width=0, fill_color=colour,
                  fill_opacity=0.3)
    r.move_to([lo * SCALE + r.width / 2, 0, 0])
    return VGroup(r, label(text, 16).move_to(r))


def mark(v, text, colour):
    tri = Triangle(color=colour, fill_opacity=1).scale(0.1).rotate(3.14159)
    tri.move_to([v * SCALE, 0.42, 0])
    return VGroup(tri, label(text, 14, colour, mono=True).next_to(tri, UP, buff=0.08))


class ButtonLadder(Scene):
    def construct(self):
        t = title("Reading the keys")
        self.add(t)
        bar = VGroup(zone(0, 0x5C0, "#EB5757", "Down"), zone(0x5C0, 0xC90, OURS, "Up"),
                     zone(0xC90, 0xFFF, ROM, "no key"))
        ticks = VGroup()
        for v in (0, 0x5C0, 0xC90, 0xFFF):
            ticks.add(VGroup(Line([v * SCALE, -0.35, 0], [v * SCALE, -0.5, 0], color=INK),
                             label(f"0x{v:03X}", 14, mono=True).move_to([v * SCALE, -0.68, 0])))
        marks = VGroup(mark(0x030, "~0x030", "#EB5757"), mark(0x7BA, "0x7BA", OURS),
                       mark(0xE93, "0xE93", MUTED))
        head = label("Up and Down: one resistor ladder on pad 3.0, ADC channel 1 (12 bits)",
                     SMALL, weight="BOLD")
        adc = VGroup(head, VGroup(bar, ticks, marks)).arrange(DOWN, buff=0.35)
        cap = note("each key switches in a different resistor, so the voltage, and the reading, says which one",
                   size=15).next_to(adc, DOWN, buff=0.2)

        lr_head = label("Left and Right: one pad (3.12), read twice", SMALL, weight="BOLD")
        pd = box("pull-down on: reads 1\nonly if Left is pressed", DATA, 4.6, size=16)
        pu = box("pull-up on: reads 0\nonly if Right is pressed", DATA, 4.6, size=16)
        lr = VGroup(lr_head, VGroup(pd, pu).arrange(RIGHT, buff=0.3)).arrange(DOWN, buff=0.25)

        c_head = label("Centre: the power key", SMALL, weight="BOLD")
        cb = box("PMU register 0x2A, bit 1\nread over the PMU bridge", HW, 4.2, size=16)
        ce = VGroup(c_head, cb).arrange(DOWN, buff=0.25)

        low = VGroup(lr, ce).arrange(RIGHT, buff=0.8, aligned_edge=UP)
        whole = VGroup(adc, cap, low).arrange(DOWN, buff=0.55)
        place(whole, t)
        self.add(whole)
