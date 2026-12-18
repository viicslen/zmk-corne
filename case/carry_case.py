"""Carry cases for the Eyelash Corne in its stock "new-corne" case:

- rect_base / rect_lid: rectangular clamshell, one half per tray, keycaps toward the seam.
- fitted_base / fitted_lid: the same clamshell with case-shaped trays.
- cover_left / cover_right: case-shaped cap that slips over a half's keycaps and grips its case.
- sleeve: both halves stacked face to face slide in from the pinky side.

The outline comes from the vendor's left-half top shell (vendor_top_shell.step, kept out of git:
3Dmodel/new-corne/corne上壳.stp in the vendor's instructions zip); the vendor's readme says the
right half is its mirror. Keycap height is still an estimate: measure BOARD_H.
"""
from build123d import *

SHELL_STEP = "vendor_top_shell.step"

BOARD_H = 32.0  # desk to top of tallest keycap/knob; estimate: 17 mm shell + MX switch and keycap
CASE_EDGE_H = 17.0  # desk to the top edge of the stock case

CLEAR = 2.0  # clamshell play around the board, per side
WALL = 3.0
FLOOR = 2.0
LIP_H = 4.0
LIP_T = 1.4  # inner part of the wall; the lid keeps WALL - LIP_T - LIP_CLEAR at its rim
LIP_CLEAR = 0.2  # per side; raise if the lid is too tight, lower if it falls off
NOTCH_W = 20.0
TRAY_H = FLOOR + BOARD_H + 1.0

COVER_CLEAR = 0.25  # friction fit on the stock case sides
COVER_WALL = 2.0
COVER_TOP = 2.0
GRIP_H = 6.0  # how far the cover skirt reaches down the case sides

SLEEVE_CLEAR = 1.0
SLEEVE_WALL = 2.0


def shell_outline():
    shell = import_step(SHELL_STEP)
    bb = shell.bounding_box()
    # The lower half of the wall is broken by port cutouts; higher up it is one closed ring.
    z = bb.min.Z + 0.6 * bb.size.Z
    ring = (shell & Pos(0, 0, z) * Box(1000, 1000, 0.05)).faces().filter_by(Axis.Z)
    face = max((Face(f.outer_wire()) for f in ring), key=lambda f: f.area)
    c = face.bounding_box().center()
    return Pos(-c.X, -c.Y, -c.Z) * face


SHELL = shell_outline()  # left half: pinky toward -x, thumbs toward -y
BB = SHELL.bounding_box()
_edge = [SHELL.outer_wire().position_at(i / 2000) for i in range(2000)]
_pinky = [p.Y for p in _edge if p.X < BB.min.X + 0.5]
PINKY_Y = (min(_pinky) + max(_pinky)) / 2


def outline(k, flip=False):
    face = mirror(SHELL, Plane.YZ) if flip else SHELL
    return offset(face, k, kind=Kind.ARC) if k else face


def swept(k, length):
    """outline(k) plus everything up to `length` mm on its -x side: the path it slides along."""
    wire = outline(k).face().outer_wire()
    pts = [wire.position_at(i / 4000) for i in range(4000)]
    step = 0.5
    right = {}
    for p in pts:
        b = round(p.Y / step)
        right[b] = max(right.get(b, -1e9), p.X)
    # Staircase over the y bins, so every sampled point stays inside.
    stairs = [v for b in sorted(right) for v in ((right[b], (b - 0.5) * step), (right[b], (b + 0.5) * step))]
    x0 = min(p.X for p in pts) - length
    face = Polygon(*stairs, (x0, stairs[-1][1]), (x0, stairs[0][1]), align=None)
    assert (outline(k) - face).area < 1.0
    return face


def ext(face, h, z=0.0):
    # Explicit dir: mirrored and offset faces don't keep an upward normal.
    return Pos(0, 0, z) * extrude(face, h, dir=(0, 0, 1))


def tray(prof, with_lip, notch_x, notch_y):
    body = ext(prof(CLEAR + WALL), TRAY_H)
    if with_lip:
        body += ext(prof(CLEAR + LIP_T), LIP_H + 0.1, TRAY_H - 0.1)
    else:
        body -= ext(prof(CLEAR + LIP_T + LIP_CLEAR), LIP_H + 0.1, TRAY_H - LIP_H)
    body -= ext(prof(CLEAR), TRAY_H + LIP_H, FLOOR)
    # Thumbnail notch in the outer part of the rim, for splitting the closed case.
    body -= Pos(notch_x, notch_y, TRAY_H) * Box(2 * (WALL - LIP_T - LIP_CLEAR), NOTCH_W, 3)
    return body


def rect(k):
    return RectangleRounded(BB.size.X + 2 * k, BB.size.Y + 2 * k, 1 + k)


def cover(flip):
    depth = BOARD_H - CASE_EDGE_H + GRIP_H + 1.0
    body = ext(outline(COVER_CLEAR + COVER_WALL, flip), COVER_TOP + depth)
    return body - ext(outline(COVER_CLEAR, flip), depth + 0.1, COVER_TOP)


def sleeve():
    bb = outline(SLEEVE_CLEAR).bounding_box()
    h = 2 * BOARD_H + 1.0  # halves stacked keycaps to keycaps
    w, d = bb.max.X - bb.min.X + SLEEVE_WALL, bb.max.Y - bb.min.Y + 2 * SLEEVE_WALL
    cy = (bb.min.Y + bb.max.Y) / 2
    body = Pos(bb.min.X + w / 2, cy, 0) * Box(w, d, h + 2 * SLEEVE_WALL, align=(Align.CENTER, Align.CENTER, Align.MIN))
    body -= ext(swept(SLEEVE_CLEAR, 400), h, SLEEVE_WALL)
    body -= Pos(bb.min.X, cy, -1) * Cylinder(15, h + 2 * SLEEVE_WALL + 2, align=(Align.CENTER, Align.CENTER, Align.MIN))
    # Stand it on its closed end so the pocket is a straight vertical shaft.
    body = Rot(0, 90, 0) * body
    return Pos(0, 0, -body.bounding_box().min.Z) * body


OUT = CLEAR + WALL
parts = {
    "rect_base": tray(rect, True, -(BB.size.X / 2 + OUT), 0),
    "rect_lid": tray(rect, False, BB.size.X / 2 + OUT, 0),
    # The lid flips over onto the base, so its outline is mirrored to land on the base's.
    "fitted_base": tray(lambda k: outline(k), True, BB.min.X - OUT, PINKY_Y),
    "fitted_lid": tray(lambda k: outline(k, flip=True), False, -(BB.min.X - OUT), PINKY_Y),
    "cover_left": cover(False),
    "cover_right": cover(True),
    "sleeve": sleeve(),
}

if __name__ == "__main__":
    for name, part in parts.items():
        m = Mesher()
        m.add_shape(part, linear_deflection=0.01, angular_deflection=0.1)
        m.write(f"{name}.stl")
