# SPDX-License-Identifier: CC-BY-SA-4.0
"""USB: enumeration on endpoint 0, then mass storage on endpoint 1 (player/usb.c)."""
from manim import Scene, VGroup, DashedLine
from common import *


class UsbBot(Scene):
    def construct(self):
        t = title("USB: enumeration, then SCSI over bulk")
        self.add(t)
        X = [-5.6, -1.6]
        heads = VGroup(box("PC (host)", HOST, 2.6), box("player", OURS, 2.6))
        for h, x in zip(heads, X):
            h.move_to([x, 2.6, 0])
        lines = VGroup(*[DashedLine([x, 2.15, 0], [x, -3.7, 0], color=MUTED, dash_length=0.1)
                         for x in X])
        msgs = [(0, "bus reset", None), (0, "GET_DESCRIPTOR (device)", None), (1, "descriptor", None),
                (0, "SET_ADDRESS n", "switch to n only after\nthe status stage"),
                (0, "GET_DESCRIPTOR (config, strings)", None), (0, "SET_CONFIGURATION 1", None)]
        g = VGroup()
        y = 1.75
        for d, text, side in msgs:
            a, b = (X[0], X[1]) if d == 0 else (X[1], X[0])
            ar = arrow([a, y, 0], [b, y, 0], color=HOST if d == 0 else OURS, buff=0.05)
            g.add(ar, label(text, 15).next_to(ar, UP, buff=0.05))
            if side:
                g.add(note(side, size=14, color=WARN).next_to(ar, DOWN, buff=0.05))
            y -= 0.78 if not side else 1.35
        ep0 = note("endpoint 0, 64-byte packets", size=15).move_to([(X[0] + X[1]) / 2, -3.55, 0])

        # bulk-only transport on the right
        cbw = box("CBW, 31 bytes\n\"USBC\", tag, length,\nSCSI command (READ(10) ...)", HOST, 4.6, size=16)
        data = box("data: 512-byte sectors\nin 32-byte packets", DATA, 4.6, size=16)
        csw = box("CSW, 13 bytes\n\"USBS\", tag, status", OURS, 4.6, size=16)
        bot = VGroup(label("then, for every command:", SMALL, weight="BOLD"), cbw, data, csw
                     ).arrange(DOWN, buff=0.35)
        bot.move_to([3.9, -0.4, 0])
        arr = VGroup(arrow(cbw.get_bottom(), data.get_top(), buff=0.05),
                     arrow(data.get_bottom(), csw.get_top(), buff=0.05))
        side = note("endpoint 1 OUT (PC to player)\nand IN (player to PC)", size=15).next_to(bot, DOWN, buff=0.25)
        whole = VGroup(heads, lines, g, ep0, bot, arr, side)
        place(whole, t)
        self.add(whole)
