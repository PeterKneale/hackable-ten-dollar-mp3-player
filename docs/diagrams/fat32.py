# SPDX-License-Identifier: CC-BY-SA-4.0
"""FAT32 on the card, then a walk along one file's cluster chain."""
from manim import (Scene, VGroup, Rectangle, FadeIn, Create, Indicate, SurroundingRectangle,
                   Transform, ReplacementTransform, Write)
from common import *


def strip(parts, height=0.75):
    g = VGroup()
    for text, w, col in parts:
        r = Rectangle(width=w, height=height, stroke_color=INK, stroke_width=2, fill_color=col,
                      fill_opacity=0.25)
        g.add(VGroup(r, label(text, 15).move_to(r)))
    return g.arrange(RIGHT, buff=0)


class Fat32(Scene):
    def construct(self):
        t = title("FAT32: where a file's pieces are")
        self.add(t)
        disk = strip([("MBR", 1.1, ROM), ("gap", 1.0, "#FFFFFF"), ("boot\nsector", 1.3, HW),
                      ("reserved", 1.3, ROM), ("FAT 1", 1.6, OURS), ("FAT 2", 1.6, OURS),
                      ("data: clusters 2, 3, 4 ...", 4.4, DATA)])
        notes = VGroup(
            note("partition\ntable", size=14).next_to(disk[0], DOWN, buff=0.1),
            note("sizes, where\nthe FAT is", size=14).next_to(disk[2], DOWN, buff=0.1),
            note("one 4-byte entry\nper cluster", size=14).next_to(VGroup(disk[4], disk[5]), DOWN, buff=0.1),
            note("folders and files", size=14).next_to(disk[6], DOWN, buff=0.1))
        top = VGroup(disk, notes)

        # FAT entries 2..11 and the matching clusters
        vals = {2: "EOC", 3: "4", 4: "EOC", 5: "6", 6: "9", 7: "0", 8: "EOC", 9: "EOC", 10: "0", 11: "0"}
        fat = VGroup()
        for n in range(2, 12):
            r = Rectangle(width=1.05, height=0.7, stroke_color=INK, stroke_width=2,
                          fill_color=OURS, fill_opacity=0.15)
            fat.add(VGroup(r, label(vals[n], 16, mono=True).move_to(r),
                           label(str(n), 13, MUTED, mono=True).next_to(r, UP, buff=0.05)))
        fat.arrange(RIGHT, buff=0.08)
        fl = label("top: FAT entry n holds the number of the cluster after cluster n", 17)
        clus = VGroup()
        for n in range(2, 12):
            r = Rectangle(width=1.05, height=0.7, stroke_color=INK, stroke_width=2,
                          fill_color=DATA, fill_opacity=0.12)
            clus.add(VGroup(r, label(f"#{n}", 15, mono=True).move_to(r)))
        clus.arrange(RIGHT, buff=0.08)
        cl = label("bottom: the data clusters themselves", 17)
        dir_e = box("directory entry: \"song.mp3\", first cluster 5, size 1500 bytes", HW, size=16)
        end = note("entry 9 holds EOC (end of chain): the file is clusters 5, 6, 9", size=17,
                   color=WARN)
        low = VGroup(dir_e, fat, clus, fl, cl, end).arrange(DOWN, buff=0.22)
        for m in (fat, clus):
            m.shift(DOWN * 0.45)
        for m in (fl, cl, end):
            m.shift(DOWN * 0.7)
        whole = VGroup(top, low).arrange(DOWN, buff=0.45)
        place(whole, t)

        self.play(FadeIn(disk), FadeIn(notes), run_time=1)
        self.play(FadeIn(VGroup(dir_e, fat, clus, fl, cl)), run_time=1)
        chain = [5, 6, 9]
        sx = fat[3][2].get_x()
        start = arrow([sx, dir_e.get_bottom()[1], 0], fat[3][2].get_top(), color=WARN, buff=0.08)
        self.play(Create(start), run_time=0.6)
        for k, c in enumerate(chain):
            i = c - 2
            col = SurroundingRectangle(VGroup(fat[i][0], clus[i]), color=WARN, buff=0.05,
                                       stroke_width=5)
            badge = label(str(k + 1), 18, WARN, weight="BOLD").next_to(clus[i], DOWN, buff=0.08)
            self.play(Create(col), FadeIn(badge), run_time=0.6)
            if k + 1 < len(chain):
                n = chain[k + 1] - 2
                hop = arrow(fat[i][0].get_top() + UP * 0.3 + RIGHT * 0.3,
                            fat[n][0].get_top() + UP * 0.3 + LEFT * 0.3,
                            color=WARN, buff=0.05, path_arc=-1.0)
                self.play(Create(hop), run_time=0.6)
        self.play(FadeIn(end), run_time=0.6)
        self.wait(2.5)
