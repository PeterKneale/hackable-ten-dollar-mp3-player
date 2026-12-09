# SPDX-License-Identifier: CC-BY-SA-4.0
"""Shared look for the tutorial diagrams: white background, dark text, one
accent colour per kind of thing. Text only (no LaTeX), so the stock
manimcommunity/manim image renders everything."""
from manim import (DOWN, LEFT, RIGHT, UP, Arrow, Paragraph, RoundedRectangle, Text, VGroup,
                   config)

config.background_color = "#FFFFFF"

INK = "#1F2933"        # text and outlines
MUTED = "#7B8794"      # secondary text
SANS = "Noto Sans"
MONO = "Noto Mono"

# one colour per concept, used the same way in every diagram
ROM = "#9AA5B1"        # boot ROM, vendor code: grey
OURS = "#2F80ED"       # our code: blue
DATA = "#27AE60"       # data, buffers: green
HW = "#F2994A"         # peripherals, hardware blocks: orange
WARN = "#EB5757"       # bugs, errors: red
HOST = "#9B51E0"       # the PC: purple

BODY = 20              # font sizes: Text renders large, these read well at 800 px
SMALL = 16
TITLE = 30


def label(s, size=BODY, color=INK, mono=False, weight="NORMAL", align="center"):
    """One line of text, or several (split on newlines) centred under each other."""
    font = MONO if mono else SANS
    if "\n" in s:
        return Paragraph(*s.split("\n"), font=font, font_size=size, color=color, weight=weight,
                         alignment=align, line_spacing=0.75, disable_ligatures=True)
    return Text(s, font=font, font_size=size, color=color, weight=weight)


def title(s):
    t = label(s, TITLE, weight="BOLD")
    t.to_edge(UP, buff=0.35)
    return t


def box(text, color=OURS, width=None, height=0.8, size=BODY, mono=False, fill=0.18):
    """A rounded box with centred text; width fits the text unless given."""
    t = label(text, size, mono=mono)
    w = width if width else t.width + 0.5
    r = RoundedRectangle(corner_radius=0.12, width=w, height=max(height, t.height + 0.3),
                         stroke_color=color, stroke_width=3, fill_color=color, fill_opacity=fill)
    t.move_to(r)
    return VGroup(r, t)


def arrow(a, b, color=INK, buff=0.1, **kw):
    kw.setdefault("max_tip_length_to_length_ratio", 0.3)
    kw.setdefault("max_stroke_width_to_length_ratio", 12)
    return Arrow(a, b, color=color, buff=buff, stroke_width=4, **kw)


def note(s, color=MUTED, size=SMALL):
    return label(s, size, color)


__all__ = ["INK", "MUTED", "ROM", "OURS", "DATA", "HW", "WARN", "HOST", "BODY", "SMALL",
           "TITLE", "label", "title", "box", "arrow", "note", "LEFT", "RIGHT", "UP", "DOWN"]


def fit(group, width=13.4, height=6.6):
    """Shrink a finished layout to the frame below the title, if needed."""
    if group.width > width:
        group.scale_to_fit_width(width)
    if group.height > height:
        group.scale_to_fit_height(height)
    return group


def place(group, top, bottom=-3.85):
    """Fit a layout and centre it in the space between the title and the bottom."""
    fit(group, height=top.get_bottom()[1] - 0.3 - bottom)
    group.move_to([0, (top.get_bottom()[1] - 0.3 + bottom) / 2, 0])
    return group


__all__ += ["fit", "place"]
