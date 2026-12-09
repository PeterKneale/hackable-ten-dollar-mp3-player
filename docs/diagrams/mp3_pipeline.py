# SPDX-License-Identifier: CC-BY-SA-4.0
"""From file to speaker: player/playback.c and player/audio.c."""
from manim import Scene, VGroup, VMobject
from common import *


class Mp3Pipeline(Scene):
    def construct(self):
        t = title("Playing an MP3")
        self.add(t)
        W = 3.6
        steps = [
            ("SD card\nfat_read()", HW, "512-byte sectors"),
            ("input buffer\n16 KiB", DATA, "refilled below 2 KiB"),
            ("minimp3\none frame", OURS, "1152 samples per channel"),
            ("resample to 44.1 kHz\nlinear, 16.16 phase", OURS, "only if the file is 32 or 48 kHz"),
            ("volume\nQ15 gain", OURS, "2 dB steps, 0 = mute"),
            ("ring\n12288 frames", DATA, "278 ms of audio"),
            ("DMA channel 2\n1024-frame chunks", HW, "IRQ 62 starts the next"),
            ("codec DAC\nand amplifier", HW, "speaker or headphones"),
        ]
        boxes = VGroup()
        for text, col, sub in steps:
            b = box(text, col, W, height=1.05, size=17)
            boxes.add(VGroup(b, note(sub, size=14).next_to(b, DOWN, buff=0.08)))
        row1 = VGroup(*boxes[:4]).arrange(RIGHT, buff=0.55, aligned_edge=UP)
        row2 = VGroup(*boxes[4:]).arrange(RIGHT, buff=0.55, aligned_edge=UP)
        rows = VGroup(row1, row2).arrange(DOWN, buff=1.1)
        place(rows, t)
        arrs = VGroup()
        for a, b in zip(boxes[:3], boxes[1:4]):
            arrs.add(arrow(a[0].get_right(), b[0].get_left(), buff=0.05))
        for a, b in zip(boxes[4:7], boxes[5:8]):
            arrs.add(arrow(a[0].get_right(), b[0].get_left(), buff=0.05))
        # row 1 to row 2: down from the last box, left along the gap, down into the first
        y_mid = (boxes[3][1].get_bottom()[1] + boxes[4][0].get_top()[1]) / 2
        x0, x1 = boxes[3][0].get_x(), boxes[4][0].get_x()
        path = VMobject(stroke_color=INK, stroke_width=4).set_points_as_corners(
            [boxes[3][1].get_bottom() + DOWN * 0.08, [x0, y_mid, 0], [x1, y_mid, 0]])
        arrs.add(path, arrow([x1, y_mid, 0], boxes[4][0].get_top(), buff=0.02))
        cpu = note("blue: CPU work in the main loop     orange: hardware     green: buffers", size=15)
        cpu.to_edge(DOWN, buff=0.3)
        self.add(rows, arrs, cpu)
