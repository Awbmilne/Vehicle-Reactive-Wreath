#!/usr/bin/env python3
"""3D view of the wreaths from the controller's emulator stream.

Each wreath is drawn as a semi-transparent forest-green torus with its LED string
wound helically around the tube, the way lights are wrapped around a real wreath.
LEDs on the far side of the tube show through the body, and lit LEDs tint the
greenery around them.

    python tools/wreath_visualizer.py              # auto-detect the Nano
    python tools/wreath_visualizer.py --port COM8 --wraps 12

Drag to rotate both wreaths, double-click to reset the view. Buttons and the
console are the same as in wreath_emulator.py.
"""

import argparse
import math
import sys
import tkinter as tk

import serial

from wreath_emulator import BAUD, LED_COUNT, App, Link, find_port, first_half_on_screen_left, hex_color

PANEL = 440                 # canvas square per wreath, px
MAJOR_R = 130               # ring radius (centre of the tube), px
MINOR_R = 42                # tube radius, px
LED_LIFT = 1.12             # LEDs sit slightly outside the greenery
CAMERA_DIST = 5 * MAJOR_R   # perspective strength
MESH_U, MESH_V = 48, 14     # greenery facets around the ring / around the tube

DEFAULT_YAW, DEFAULT_PITCH = math.radians(28), math.radians(-18)
LIGHT = (-0.45, 0.55, 0.70)          # direction to the light (x right, y up, z towards viewer)
GREEN = (34, 139, 34)                # forest green
BACKGROUND = (17, 17, 17)            # canvas colour (#111)
BODY_OPACITY = 0.55                  # 1 = solid greenery, 0 = invisible
UNLIT_BULB = (38, 38, 34)
GLOW_REACH = 1.2 * MINOR_R          # how far an LED lights the greenery, model px
GLOW_GAIN = 0.35


def _norm(v):
    n = math.sqrt(sum(c * c for c in v))
    return tuple(c / n for c in v)


def _mix(a, b, t):
    """t of colour a over (1 - t) of colour b."""
    return tuple(x * t + y * (1 - t) for x, y in zip(a, b))


LIGHT = _norm(LIGHT)

# Tk cannot blend, so transparency is composited here: a facet shows its own lit colour
# over what lies behind it - the unlit inner back wall of the tube over the background.
BEHIND_FACET = _mix(tuple(c * 0.3 for c in GREEN), BACKGROUND, BODY_OPACITY)
# LEDs on the far side of the tube are seen through one layer of body, tinted by it,
# and light up the patch of body in front of them.
THROUGH_BODY = tuple(c * 0.6 for c in GREEN)
THROUGH_TINT = 0.35                  # how much the body tints a far-side LED
THROUGH_GLOW_REACH = 16.0            # screen px around a far-side LED that glows
THROUGH_GLOW_GAIN = 0.9 * (1 - BODY_OPACITY)


class TorusWreath:
    """A torus-shaped wreath with the LED string wound around the tube.

    Model space: the wreath hangs upright facing the viewer; x right, y up, z out of
    the screen. LED i sits at angle u around the ring (LED 0 at the top, running down
    the vehicle's left side first, as in the flat view) and angle v around the tube,
    making `wraps` turns around the tube over the whole string.
    """

    wraps = 9
    yaw, pitch = DEFAULT_YAW, DEFAULT_PITCH

    def __init__(self, canvas, cx, cy, title, is_front):
        self.canvas, self.cx, self.cy, self.is_front = canvas, cx, cy, is_front
        self.title = title
        self.swap = None
        self.items = []          # all canvas items of this wreath
        self.leds = []           # (core_item, halo_item) per LED
        self.facets = []         # (item, shade, [(led, weight), ...]) per visible facet
        self.rgb = [(0, 0, 0)] * LED_COUNT
        self.fills = {}          # item -> last fill, to skip unchanged updates
        self.set_swap(False)

    # ----------------------------------------------------------- geometry --
    def _sign(self):
        return -1 if first_half_on_screen_left(self.is_front, self.swap) else 1

    def _point(self, u, v, lift=1.0):
        """Surface point and outward normal at ring angle u, tube angle v."""
        s = self._sign()
        radial = (s * math.sin(u), math.cos(u), 0.0)   # from ring centre outwards
        normal = (math.cos(v) * radial[0], math.cos(v) * radial[1], math.sin(v))
        r = MINOR_R * lift
        p = (MAJOR_R * radial[0] + r * normal[0], MAJOR_R * radial[1] + r * normal[1], r * normal[2])
        return p, normal

    def _led_angles(self, i):
        u = 2 * math.pi * (i + 0.5) / LED_COUNT
        v = math.pi / 2 + 2 * math.pi * self.wraps * (i + 0.5) / LED_COUNT  # LED 0 on the front face
        return u, v

    @staticmethod
    def _rotate(p):
        cy, sy = math.cos(TorusWreath.yaw), math.sin(TorusWreath.yaw)
        cp, sp = math.cos(TorusWreath.pitch), math.sin(TorusWreath.pitch)
        x, y, z = p
        x, z = x * cy + z * sy, -x * sy + z * cy      # yaw about the vertical axis
        y, z = y * cp - z * sp, y * sp + z * cp       # pitch about the horizontal axis
        return x, y, z

    def _project(self, p):
        x, y, z = p
        f = CAMERA_DIST / (CAMERA_DIST - z)
        return self.cx + x * f, self.cy - y * f, f

    def set_swap(self, swap):
        if swap != self.swap:
            self.swap = swap
            self._build_model()
            self.rebuild()

    def _build_model(self):
        """View-independent geometry: LED positions, facets and which LEDs light each facet."""
        self.led_pos, self.led_normal, self.led_tube_centre = [], [], []
        for i in range(LED_COUNT):
            u, v = self._led_angles(i)
            p, n = self._point(u, v, lift=LED_LIFT)
            self.led_pos.append(p)
            self.led_normal.append(n)
            self.led_tube_centre.append(self._point(u, v, lift=0.0)[0])
        self.model_facets = []
        for a in range(MESH_U):
            for b in range(MESH_V):
                u0, u1 = 2 * math.pi * a / MESH_U, 2 * math.pi * (a + 1) / MESH_U
                v0, v1 = 2 * math.pi * b / MESH_V, 2 * math.pi * (b + 1) / MESH_V
                centre, normal = self._point((u0 + u1) / 2, (v0 + v1) / 2)
                corners = [self._point(u, v)[0] for u, v in ((u0, v0), (u1, v0), (u1, v1), (u0, v1))]
                glow = []
                for i, lp in enumerate(self.led_pos):
                    d = math.dist(centre, lp)
                    if d < GLOW_REACH:
                        glow.append((i, (1 - d / GLOW_REACH) ** 2))
                self.model_facets.append((centre, normal, corners, glow))

    def rebuild(self):
        """Recreate all canvas items for the current view, in back-to-front order."""
        for item in self.items:
            self.canvas.delete(item)
        self.items, self.leds, self.facets, self.fills = [], [None] * LED_COUNT, [], {}
        self.led_behind = [False] * LED_COUNT
        drawables = []  # (depth, kind, data)

        behind_screen = []  # (led, x, y) of far-side LEDs
        for i, lp in enumerate(self.led_pos):
            rp = self._rotate(lp)
            depth = rp[2] + 0.5
            projected = self._project(rp)
            if not self._faces_viewer(rp, self._rotate(self.led_normal[i])):
                # On the far side of the tube: draw it just in front of that tube section's
                # near surface, so it shows through the body there but is still covered by
                # any nearer part of the wreath.
                self.led_behind[i] = True
                depth = self._rotate(self.led_tube_centre[i])[2] + MINOR_R + 0.1
                behind_screen.append((i, projected[0], projected[1], depth))
            drawables.append((depth, "led", (i, projected)))

        for centre, normal, corners, glow in self.model_facets:
            rc, rn = self._rotate(centre), self._rotate(normal)
            if not self._faces_viewer(rc, rn):
                continue  # back wall: its look is folded into BEHIND_FACET
            shade = 0.28 + 0.72 * max(0.0, sum(n * l for n, l in zip(rn, LIGHT)))
            projected = [self._project(self._rotate(c)) for c in corners]
            # Far-side LEDs glow through this facet if they sit just behind it on screen.
            fx = sum(p[0] for p in projected) / 4
            fy = sum(p[1] for p in projected) / 4
            through = []
            for i, x, y, led_depth in behind_screen:
                d = math.hypot(fx - x, fy - y)
                if d < THROUGH_GLOW_REACH and led_depth - MINOR_R * 2.5 < rc[2]:
                    through.append((i, THROUGH_GLOW_GAIN / GLOW_GAIN * (1 - d / THROUGH_GLOW_REACH) ** 2))
            drawables.append((rc[2], "facet", (projected, shade, glow + through)))

        drawables.sort(key=lambda d: d[0])  # far (negative z) first
        for _, kind, data in drawables:
            if kind == "facet":
                corners, shade, glow = data
                item = self.canvas.create_polygon(
                    [c for x, y, _ in corners for c in (x, y)], outline="", fill="#000")
                self.items.append(item)
                self.facets.append((item, shade, glow))
            else:
                i, (x, y, f) = data
                core_r, halo_r = (2.2 * f, 4.5 * f) if self.led_behind[i] else (2.6 * f, 5.5 * f)
                halo = self.canvas.create_oval(x - halo_r, y - halo_r, x + halo_r, y + halo_r, outline="", fill="")
                core = self.canvas.create_oval(x - core_r, y - core_r, x + core_r, y + core_r, outline="", fill="#000")
                self.items += [halo, core]
                self.leds[i] = (core, halo)

        self._labels()
        self.paint()

    @staticmethod
    def _faces_viewer(rotated_point, rotated_normal):
        to_eye = _norm((-rotated_point[0], -rotated_point[1], CAMERA_DIST - rotated_point[2]))
        return sum(n * e for n, e in zip(rotated_normal, to_eye)) > 0

    def _labels(self):
        y_top = self.cy - (MAJOR_R + MINOR_R) - 40
        self.items.append(self.canvas.create_text(self.cx, y_top, text=self.title, fill="#ddd",
                                                  font=("Segoe UI", 13, "bold")))
        # Vehicle left/right: LEDs 0-49 are left unless swapped. Labels stay at the panel
        # edges, on whichever side that half of the wreath currently projects to.
        first_half, second_half = ("L", "R") if not self.swap else ("R", "L")
        x_first, _, _ = self._project(self._rotate((self._sign() * MAJOR_R, 0.0, 0.0)))
        d = MAJOR_R + MINOR_R + 26
        for text, side in ((first_half, 1), (second_half, -1)):
            x = self.cx + (d if (x_first > self.cx) == (side == 1) else -d)
            self.items.append(self.canvas.create_text(x, self.cy, text=text, fill="#888", font=("Segoe UI", 11)))

    # -------------------------------------------------------------- paint --
    def _set_fill(self, item, fill):
        if self.fills.get(item) != fill:
            self.fills[item] = fill
            self.canvas.itemconfig(item, fill=fill)

    def paint(self):
        rgb = self.rgb
        for item, shade, glow in self.facets:
            r, g, b = (c * shade for c in GREEN)
            for i, w in glow:
                lr, lg, lb = rgb[i]
                k = w * GLOW_GAIN
                r += lr * k
                g += lg * k
                b += lb * k
            fill = _mix((r, g, b), BEHIND_FACET, BODY_OPACITY)
            # quantise so tiny twinkle changes do not repaint every facet
            self._set_fill(item, hex_color(tuple(min(255, int(c)) & 0xF8 for c in fill)))
        for i, (core, halo) in enumerate(self.leds):
            c = rgb[i]
            behind = self.led_behind[i]
            if max(c) < 12:
                bulb = _mix(THROUGH_BODY, UNLIT_BULB, THROUGH_TINT) if behind else UNLIT_BULB
                self._set_fill(core, hex_color(tuple(int(v) for v in bulb)))
                self._set_fill(halo, "")
                continue
            # halo in the LED's colour; core washes towards white the brighter the LED is
            hot = 0.5 * max(c) / 255
            core_rgb = tuple(v + (255 - v) * hot for v in c)
            halo_rgb = c
            if behind:  # seen through the body: tinted green, halo more so (it is fainter)
                core_rgb = _mix(THROUGH_BODY, core_rgb, THROUGH_TINT)
                halo_rgb = _mix(THROUGH_BODY, halo_rgb, THROUGH_TINT + 0.25)
            self._set_fill(halo, hex_color(tuple(min(255, int(v)) & 0xF8 for v in halo_rgb)))
            self._set_fill(core, hex_color(tuple(min(255, int(v)) for v in core_rgb)))

    def show(self, colors):
        self.rgb = colors
        self.paint()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", help="serial port, e.g. COM8 or /dev/ttyUSB0 (default: auto-detect)")
    parser.add_argument("--baud", type=int, default=BAUD)
    parser.add_argument("--wraps", type=float, default=TorusWreath.wraps,
                        help="turns the LED string makes around the tube (default %(default)s)")
    args = parser.parse_args()
    TorusWreath.wraps = args.wraps

    port = args.port or find_port()
    try:
        link = Link(port, args.baud)
    except serial.SerialException as e:
        sys.exit(f"Could not open {port}: {e}")

    root = tk.Tk()
    app = App(root, link, view=TorusWreath, panel=PANEL, title="Jeep Wreath Visualizer",
              momentary_brake=True)
    wreaths = (app.front, app.rear)

    drag = {"pending": False}

    def redraw_view():
        drag["pending"] = False
        for w in wreaths:
            w.rebuild()

    def schedule_redraw():
        # Mouse motion arrives faster than a redraw; coalesce into one per ~30 ms.
        if not drag["pending"]:
            drag["pending"] = True
            root.after(30, redraw_view)

    def on_press(e):
        drag.update(x=e.x, y=e.y, yaw=TorusWreath.yaw, pitch=TorusWreath.pitch)

    def on_drag(e):
        TorusWreath.yaw = drag["yaw"] + (e.x - drag["x"]) * 0.01
        TorusWreath.pitch = max(-1.5, min(1.5, drag["pitch"] - (e.y - drag["y"]) * 0.01))
        schedule_redraw()

    def on_reset(_e):
        TorusWreath.yaw, TorusWreath.pitch = DEFAULT_YAW, DEFAULT_PITCH
        schedule_redraw()

    app.canvas.bind("<ButtonPress-1>", on_press)
    app.canvas.bind("<B1-Motion>", on_drag)
    app.canvas.bind("<Double-Button-1>", on_reset)
    root.mainloop()


if __name__ == "__main__":
    main()
