# SPDX-License-Identifier: CC-BY-SA-4.0
"""How code gets to run: the boot ROM either starts the stock firmware from
flash or, with Down held, becomes a USB device that the PC loads us through."""
from manim import Scene, VGroup, FadeIn, GrowArrow, Create, Indicate, Dot, MoveAlongPath, Line
from common import *


class BootFlow(Scene):
    def construct(self):
        t = title("Boot: two ways in")
        self.add(t)
        W = 4.1
        power = box("Power on or RESET", ROM, W)
        down = box("Boot ROM: is Down held?", ROM, W)
        usb = box("USB recovery mode\ndevice 301a:2800", ROM, W, size=SMALL)
        write = box("PC writes RAM\nCDB 0xC0, command 9", HOST, W, size=SMALL)
        run = box("PC calls it: command 10\nwith r4 = 0x800DE8", HOST, W, size=SMALL)
        ours = box("our code runs and returns;\nthe ROM sends its reply\n(64 bytes at most)",
                   OURS, W, size=SMALL)
        player = box("the player instead drops\ninto thread mode with its\nown stack and vectors",
                     OURS, W, size=SMALL)
        stock = box("stock bootloader", ROM, W)
        copy = box("copies flash 0xE430..0xF430\nto SRAM 0x804C00, calls it", ROM, W, size=SMALL)

        X = [-4.7, 0, 4.7]
        Y = [2.6, 1.2, -0.2, -1.6, -3.1]
        for m, (c, r) in [(power, (0, 0)), (down, (1, 0)), (usb, (0, 1)), (write, (0, 2)),
                          (run, (0, 3)), (ours, (1, 3)), (player, (1, 4)), (stock, (2, 1)),
                          (copy, (2, 2))]:
            m.move_to([X[c], Y[r], 0])

        a = [arrow(power.get_right(), down.get_left())]
        no = arrow(down.get_right() + DOWN * 0.2, stock.get_top() + LEFT * 0.8, color=ROM)
        nol = note("no").next_to(no.get_center(), DOWN + LEFT, buff=0.08)
        yes = arrow(down.get_left() + DOWN * 0.2, usb.get_top() + RIGHT * 0.8, color=OURS)
        yesl = note("yes").next_to(yes.get_center(), DOWN + RIGHT, buff=0.08)
        s1 = arrow(stock.get_bottom(), copy.get_top(), color=ROM)
        l1 = arrow(usb.get_bottom(), write.get_top(), color=HOST)
        l2 = arrow(write.get_bottom(), run.get_top(), color=HOST)
        l3 = arrow(run.get_right(), ours.get_left(), color=OURS)
        l4 = arrow(ours.get_bottom(), player.get_top(), color=OURS)

        seq = [power, a[0], down, no, nol, stock, s1, copy, yes, yesl, usb, l1, write,
               l2, run, l3, ours, l4, player]
        for m in seq:
            self.play(GrowArrow(m) if m in (a + [no, yes, s1, l1, l2, l3, l4]) else FadeIn(m),
                      run_time=0.35)
        self.play(Indicate(player, color=OURS, scale_factor=1.05), run_time=0.8)
        self.wait(2)
