# SPDX-License-Identifier: CC-BY-SA-4.0
"""Talking to the power chip through the bridge (lib/hw.c), and reading the battery."""
from manim import Scene, VGroup, DoubleArrow
from common import *


class PowerPmu(Scene):
    def construct(self):
        t = title("The PMU bridge and the battery")
        self.add(t)
        cpu = box("CPU", OURS, 2.2, height=3.2)
        regs = VGroup(*[box(s, HW, 3.9, size=15, mono=True) for s in (
            "CMD     0x40085104", "WDATA   0x40085108", "RDATA   0x4008510C", "STATUS  0x40085110")]
                      ).arrange(DOWN, buff=0.12)
        bl = label("bridge registers", SMALL, weight="BOLD").next_to(regs, UP, buff=0.15)
        pmu = box("PMU\n(power chip)", ROM, 2.6, height=3.2)
        row = VGroup(cpu, VGroup(bl, regs), pmu).arrange(RIGHT, buff=0.7)

        seq = label("read one register", SMALL, weight="BOLD")
        steps = label("\n".join((
            "1. check the bridge is idle and STATUS has no error",
            "2. CMD = 0x40000061 | reg << 8",
            "3. CMD = same value | 0x80000000 (start)",
            "4. poll until bit 31 clears (500 us apart, 64 tries)",
            "5. value = RDATA & 0xFF")), 16, align="left")
        left = VGroup(seq, steps).arrange(DOWN, aligned_edge=LEFT, buff=0.2)

        bat = label("battery voltage", SMALL, weight="BOLD")
        bsteps = label("\n".join((
            "write 0x47 with bit 4 set: start a conversion",
            "wait 20 ms",
            "read 0x2E: raw value, 7 bits",
            "mV = 2800 + raw x 14.173",
            "0x2A bit 2: USB power present")), 16, align="left")
        right = VGroup(bat, bsteps).arrange(DOWN, aligned_edge=LEFT, buff=0.2)
        low = VGroup(left, right).arrange(RIGHT, buff=1.0, aligned_edge=UP)
        whole = VGroup(row, low).arrange(DOWN, buff=0.6)
        place(whole, t)
        y = regs.get_center()[1]
        a1 = DoubleArrow([cpu.get_right()[0], y, 0], [regs.get_left()[0], y, 0], color=INK, buff=0.1,
                         stroke_width=4, max_tip_length_to_length_ratio=0.3)
        a2 = DoubleArrow([regs.get_right()[0], y, 0], [pmu.get_left()[0], y, 0], color=INK, buff=0.1,
                         stroke_width=4, max_tip_length_to_length_ratio=0.3)
        whole.add(a1, a2)
        self.add(whole)
