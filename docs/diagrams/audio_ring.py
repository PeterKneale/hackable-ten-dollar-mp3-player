# SPDX-License-Identifier: CC-BY-SA-4.0
"""The audio ring in player/audio.c: 12288 frames played by DMA in 1024-frame
chunks. A chunk must never cross the end of the ring."""
from manim import (Scene, VGroup, Rectangle, FadeIn, FadeOut, Create, Indicate, Transform,
                   AnimationGroup, ValueTracker, always_redraw, Triangle)
from common import *

N = 12                    # 12288 / 1024 chunk slots


class AudioRing(Scene):
    def slots(self):
        g = VGroup(*[Rectangle(width=0.95, height=0.9, stroke_color=INK, stroke_width=2)
                     for _ in range(N)]).arrange(RIGHT, buff=0)
        return g

    def pointer(self, x, text, colour, up=True):
        tri = Triangle(color=colour, fill_opacity=1).scale(0.13)
        if up:
            tri.rotate(3.14159)
        lab = label(text, 16, colour)
        g = VGroup(tri, lab).arrange(UP if up else DOWN, buff=0.05)
        return g

    def construct(self):
        t = title("Audio: a ring, played in chunks")
        self.add(t)
        ring = self.slots()
        nums = VGroup(*[label(str(i * 1024), 12, MUTED, mono=True).next_to(s, DOWN, buff=0.08)
                        .align_to(s, LEFT) for i, s in enumerate(ring)])
        cap = note("12288 frames (278 ms), 4 bytes each; the DMA plays 1024 at a time, then interrupts",
                   size=16)
        whole = VGroup(ring, nums, cap).arrange(DOWN, buff=0.3)
        whole.move_to([0, 1.0, 0])
        self.play(FadeIn(whole), run_time=0.8)

        def fill(i, col, op=0.35):
            r = ring[i % N].copy().set_fill(col, op).set_stroke(width=0)
            return r

        # normal running: decoder writes ahead, DMA plays aligned chunks
        dec = [fill(i, DATA) for i in range(4)]
        self.play(*[FadeIn(d) for d in dec], run_time=0.6)
        dma = SurroundingBox = Rectangle(width=0.95, height=0.9, stroke_color=OURS, stroke_width=7)
        dma.move_to(ring[0])
        dl = label("DMA", 16, OURS).next_to(dma, UP, buff=0.1)
        self.play(Create(dma), FadeIn(dl), run_time=0.4)
        for i in range(1, 4):
            self.play(dma.animate.move_to(ring[i]), dl.animate.next_to(ring[i], UP, buff=0.1),
                      FadeIn(fill(i + 3, DATA)), run_time=0.4)
        ok = note("good: every chunk starts on a 1024 boundary, and 12 chunks fill the ring exactly",
                  size=16, color=DATA).move_to([0, -0.9, 0])
        self.play(FadeIn(ok), run_time=0.5)
        self.wait(0.6)

        # the bug: after a track change, flush set rd = wr (mid-chunk)
        bug = note("old flush on a track change: rd = wr, so the next chunk starts mid-slot",
                   size=16, color=WARN).move_to([0, -1.7, 0])
        self.play(FadeIn(bug), run_time=0.5)
        off = ring[N - 1].get_center() + RIGHT * 0.45
        bad = Rectangle(width=0.95, height=0.9, stroke_color=WARN, stroke_width=7).move_to(off)
        over = note("the last chunk of each lap runs\npast the end into other memory:\na loud burst", size=15,
                    color=WARN).next_to(bad, UP, buff=0.55).shift(LEFT * 0.9)
        self.play(Transform(dma, bad), dl.animate.set_color(WARN).next_to(bad, UP, buff=0.1),
                  run_time=0.8)
        self.play(FadeIn(over), Indicate(dma, color=WARN), run_time=0.8)
        fix = note("fix: flush resets rd = wr = 0, so chunks stay aligned (audio.c audio_flush)",
                   size=16, color=OURS).move_to([0, -2.5, 0])
        good = Rectangle(width=0.95, height=0.9, stroke_color=OURS, stroke_width=7).move_to(ring[0])
        self.play(FadeIn(fix), FadeOut(over), Transform(dma, good), dl.animate.set_color(OURS).next_to(ring[0], UP, buff=0.1),
                  run_time=0.8)
        self.wait(2.5)
