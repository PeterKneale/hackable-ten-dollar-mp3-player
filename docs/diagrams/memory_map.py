# SPDX-License-Identifier: CC-BY-SA-4.0
"""Where everything lives: SRAM as this project uses it, the SPI flash, and
the peripheral blocks the drivers touch. Not to scale."""
from manim import Scene, VGroup, Rectangle, Line, DashedLine
from common import *


def column(rows, width, row_h=0.62, side=LEFT):
    """rows: (label, address, colour) from top (high address) down."""
    g = VGroup()
    for i, (text, addr, col) in enumerate(rows):
        r = Rectangle(width=width, height=row_h, stroke_color=INK, stroke_width=2,
                      fill_color=col, fill_opacity=0.25 if col != "#FFFFFF" else 0)
        r.shift(DOWN * i * row_h)
        t = label(text, SMALL).move_to(r)
        a = label(addr, 14, MUTED, mono=True).next_to(r, side, buff=0.1).align_to(r, DOWN).shift(DOWN * 0.1)
        g.add(VGroup(r, t, a))
    return g


class MemoryMap(Scene):
    def construct(self):
        self.add(title("Memory map (not to scale)"))
        sram = column([
            ("player stack, 32 KiB", "0x878000", OURS),
            ("player code + data", "0x840000", OURS),
            ("mailbox, test output", "0x83C000", HOST),
            ("used by the ROM", "0x830000", ROM),
            ("free", "0x808000", "#FFFFFF"),
            ("svc, examples", "0x806000", OURS),
            ("used by the ROM", "0x800000", ROM),
        ], 3.2)
        top = label("0x880000", 14, MUTED, mono=True)
        top.next_to(sram[0][0], LEFT, buff=0.1).align_to(sram[0][0], UP).shift(UP * 0.1)
        sh = label("SRAM, 512 KiB", BODY, weight="BOLD").next_to(sram, UP, buff=0.25)
        sram_g = VGroup(sram, top, sh)

        flash = column([
            ("settings", "0x1FC000", ROM),
            ("stock firmware", "0x00F430", ROM),
            ("boot code", "0x00E430", HW),
            ("stock data", "0x00E000", ROM),
            ("bootloader", "0x000000", ROM),
        ], 2.6, side=RIGHT)
        ftop = label("0x200000", 14, MUTED, mono=True)
        ftop.next_to(flash[0][0], RIGHT, buff=0.1).align_to(flash[0][0], UP).shift(UP * 0.1)
        fh = label("SPI flash, 2 MiB", BODY, weight="BOLD").next_to(flash, UP, buff=0.25)
        rule = note("our writes: only 0x00E000\nup to 0x1FC000", size=14).next_to(flash, DOWN, buff=0.25)
        flash_g = VGroup(flash, ftop, fh, rule)

        per = [("0x40003000", "SD host"), ("0x40009000", "audio codec"),
               ("0x40040000", "USB (MUSB)"), ("0x40080000", "clocks, gates"),
               ("0x40081000", "GPIO pads"), ("0x40082104", "1 MHz counter"),
               ("0x40084000", "PWM (backlight)"), ("0x40085100", "PMU bridge"),
               ("0x40095000", "LCD controller"), ("0x40096000", "ADC (keys)")]
        rows = VGroup(*[VGroup(label(a, 14, HW, mono=True), label(n, SMALL)).arrange(RIGHT, buff=0.2)
                        for a, n in per]).arrange(DOWN, aligned_edge=LEFT, buff=0.17)
        ph = label("Peripherals", BODY, weight="BOLD").next_to(rows, UP, buff=0.25)
        per_g = VGroup(rows, ph)

        whole = VGroup(sram_g, flash_g, per_g).arrange(RIGHT, buff=1.6, aligned_edge=UP)
        fit(whole).next_to(self.mobjects[0], DOWN, buff=0.6)
        # stock boot: flash 0xE430..0xF430 -> SRAM 0x804C00 (inside the low ROM area)
        copy = arrow(flash[2][0].get_left(), sram[6][0].get_right(), color=HW, buff=0.08)
        cl = label("at power on, the stock bootloader\ncopies it to SRAM 0x804C00", 14, HW).next_to(sram[6][0], DOWN, buff=0.2).align_to(sram[6][0], LEFT).shift(RIGHT * 2.4)
        self.add(whole, copy, cl)
