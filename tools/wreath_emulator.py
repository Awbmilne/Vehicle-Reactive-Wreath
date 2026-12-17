#!/usr/bin/env python3
"""Virtual copy of the Jeep wreaths, driven by the controller's serial port.

Connects to the controller, turns on its emulator stream (`emu on`) and draws
both wreaths live. Buttons simulate the trailer signals and a console gives
access to the full serial CLI (type `help`).

    pip install -r tools/requirements.txt
    python tools/wreath_emulator.py            # auto-detect the Nano
    python tools/wreath_emulator.py --port COM5

Opening the port resets the Nano, so the startup animation plays on connect.
"""

import argparse
import math
import queue
import re
import sys
import threading
import time
import tkinter as tk
from tkinter import colorchooser, scrolledtext

try:
    import serial
    import serial.tools.list_ports
except ImportError:
    sys.exit("pyserial is required: pip install -r tools/requirements.txt")

LED_COUNT = 100
BAUD = 500000
CH340_VID = 0x1A86  # USB-serial chip on Elegoo / most Nano clones

RING_RADIUS = 150
LED_RADIUS = 6
PANEL = 2 * RING_RADIUS + 60

# Fields of the "#S" status line, in order (see src/emulator.h).
STATUS_FIELDS = ("left", "right", "rev", "drl", "ind_l", "ind_r", "brk_l", "brk_r",
                 "bright_f", "bright_r", "booting", "front_swap", "rear_swap", "leds_paused")

# Tweakable colours, as named by the CLI's `colors` / `set` commands (see src/settings.cpp).
COLOR_NAMES = ("front", "front_turn", "rear", "brake", "rear_turn", "reverse", "boot")
# A colour as the CLI prints it: "  front_turn  0xFF4600  ..." (colors) or
# "front_turn = 0xFF4600" (reply to set).
COLOR_LINE = re.compile(r"^\s*([a-z_]+)\s+(?:=\s+)?0x([0-9A-Fa-f]{6})\b")


def find_port():
    ports = list(serial.tools.list_ports.comports())
    ch340 = [p for p in ports if p.vid == CH340_VID]
    if len(ch340) == 1:
        return ch340[0].device
    if len(ports) == 1:
        return ports[0].device
    listing = "\n".join(f"  {p.device}: {p.description}" for p in ports) or "  (none)"
    sys.exit(f"Could not pick a serial port automatically, use --port. Ports found:\n{listing}")


class Link:
    """Serial connection: a reader thread fills a queue with lines; a writer thread
    sends commands one at a time, in order."""

    def __init__(self, port, baud):
        self.ser = serial.Serial(port, baud, timeout=0.1)
        self.lines = queue.Queue()
        self.outgoing = queue.Queue()
        self.alive = True
        threading.Thread(target=self._read, daemon=True).start()
        threading.Thread(target=self._write, daemon=True).start()

    def _read(self):
        buf = b""
        while self.alive:
            try:
                buf += self.ser.read(self.ser.in_waiting or 1)
            except serial.SerialException as e:
                self.lines.put(f"! serial error: {e}")
                return
            *done, buf = buf.split(b"\n")
            for raw in done:
                self.lines.put(raw.decode("ascii", "replace").rstrip("\r"))

    def send(self, command):
        self.outgoing.put(command)

    def _write(self):
        # One writer so commands sent in quick succession (e.g. a momentary button's
        # press and release) can never interleave on the wire.
        while self.alive:
            try:
                command = self.outgoing.get(timeout=0.2)
            except queue.Empty:
                continue
            try:
                # The controller drops characters that arrive while it refreshes the LEDs.
                # A lone newline pauses its LED refresh, then the real line arrives safely.
                self.ser.write(b"\n")
                time.sleep(0.03)
                self.ser.write(command.encode("ascii") + b"\n")
            except serial.SerialException as e:
                self.lines.put(f"! serial error: {e}")

    def close(self):
        self.alive = False
        try:
            self.ser.close()
        except serial.SerialException:
            pass


def first_half_on_screen_left(is_front, swap):
    """Which side of the screen LEDs 0-49 are drawn on.

    The front wreath is drawn as seen from in front of the vehicle (its left side
    on the right of the screen), the rear as seen from behind. LEDs 0-49 are the
    vehicle's left side unless swapped.
    """
    return (not is_front) != swap


def hex_color(rgb):
    return "#%02x%02x%02x" % rgb


class Wreath:
    """Flat view: one ring of LEDs on the canvas.

    LED 0 is at the top and the string runs down the left-hand side of the vehicle
    first (unless swapped). A view gets show() with a list of (r, g, b) screen colours.
    """

    def __init__(self, canvas, cx, cy, title, is_front):
        self.canvas, self.cx, self.cy, self.is_front = canvas, cx, cy, is_front
        self.swap = None
        canvas.create_text(cx, cy - RING_RADIUS - 22, text=title, fill="#ddd", font=("Segoe UI", 13, "bold"))
        self.side_labels = [
            canvas.create_text(0, cy, fill="#888", font=("Segoe UI", 10)) for _ in range(2)]
        self.leds = [canvas.create_oval(0, 0, 0, 0, fill="#000", outline="#333") for _ in range(LED_COUNT)]
        self.colors = [None] * LED_COUNT
        self.set_swap(False)

    def set_swap(self, swap):
        if swap == self.swap:
            return
        self.swap = swap
        first_half_screen_left = first_half_on_screen_left(self.is_front, swap)
        sign = -1 if first_half_screen_left else 1
        for i, item in enumerate(self.leds):
            a = (i + 0.5) / LED_COUNT * 2 * math.pi
            x = self.cx + sign * RING_RADIUS * math.sin(a)
            y = self.cy - RING_RADIUS * math.cos(a)
            self.canvas.coords(item, x - LED_RADIUS, y - LED_RADIUS, x + LED_RADIUS, y + LED_RADIUS)
        # vehicle-left label sits on the side the first half (left, unless swapped) is drawn
        left_on_screen_left = first_half_screen_left != swap
        off = RING_RADIUS + 22
        self.canvas.itemconfig(self.side_labels[0], text="L")
        self.canvas.itemconfig(self.side_labels[1], text="R")
        self.canvas.coords(self.side_labels[0], self.cx + (-off if left_on_screen_left else off), self.cy)
        self.canvas.coords(self.side_labels[1], self.cx + (off if left_on_screen_left else -off), self.cy)

    def show(self, colors):
        for i, rgb in enumerate(colors):
            c = hex_color(rgb)
            if c != self.colors[i]:
                self.colors[i] = c
                self.canvas.itemconfig(self.leds[i], fill=c)


class App:
    """Window, serial handling, buttons and console. `view` draws one wreath
    (Wreath here, TorusWreath in wreath_visualizer.py) in a `panel`-sized square.
    With `momentary_brake` the Brake button applies the brake only while held."""

    def __init__(self, root, link, view=Wreath, panel=PANEL, title="Jeep Wreath Emulator",
                 momentary_brake=False):
        self.root, self.link = root, link
        self.status = {}
        self.raw = {"F": None, "R": None}
        self.dirty = set()
        self.brake_on = self.drl_on = self.rev_on = self.hazard_on = self.halves_on = False
        self.emu_requested = False
        self.started = time.time()

        root.title(title)
        root.configure(bg="#1e1e1e")

        self.canvas = tk.Canvas(root, width=2 * panel, height=panel, bg="#111", highlightthickness=0)
        self.canvas.pack(padx=8, pady=8)
        self.front = view(self.canvas, panel // 2, panel // 2 + 10, "FRONT (viewed from front)", True)
        self.rear = view(self.canvas, panel + panel // 2, panel // 2 + 10, "REAR (viewed from behind)", False)

        self.state_text = tk.StringVar(value="waiting for controller...")
        tk.Label(root, textvariable=self.state_text, bg="#1e1e1e", fg="#ccc",
                 font=("Consolas", 10)).pack(fill="x", padx=8)

        bar = tk.Frame(root, bg="#1e1e1e")
        bar.pack(fill="x", padx=8, pady=4)
        buttons = [
            ("◀ Left", lambda: self.indicator("left")),
            ("Right ▶", lambda: self.indicator("right")),
            ("Indicator off", self.indicators_off),
            ("Hazard", self.toggle_hazard),
            ("Brake", self.toggle_brake),
            ("Vehicle on", self.toggle_drl),  # tail/DRL input = vehicle running
            ("Reverse", self.toggle_rev),
            ("All auto", self.all_auto),
            ("Replay boot", lambda: self.send("boot")),
            ("Halves", self.toggle_halves),  # assembly aid: left half red, right half green
        ]
        self.buttons = {}
        for text, cmd in buttons:
            self.buttons[text] = tk.Button(bar, text=text, command=cmd, width=11)
            self.buttons[text].pack(side="left", padx=2)
        self.button_bg = self.buttons["Hazard"].cget("bg")
        if momentary_brake:
            # Tk sends the release to the pressed button even if the pointer has left it,
            # so the brake cannot be left on by dragging off the button.
            brake = self.buttons["Brake"]
            brake.configure(text="Brake (hold)", command="")
            brake.bind("<ButtonPress-1>", lambda _e: self.set_brake(True))
            brake.bind("<ButtonRelease-1>", lambda _e: self.set_brake(False))
        self.build_color_bar(root)
        self.gamma = tk.BooleanVar(value=True)
        tk.Checkbutton(bar, text="LED gamma", variable=self.gamma, bg="#1e1e1e", fg="#ccc",
                       selectcolor="#333", activebackground="#1e1e1e",
                       command=self.redraw).pack(side="right")

        self.console = scrolledtext.ScrolledText(root, height=12, bg="#111", fg="#ddd",
                                                 insertbackground="#ddd", font=("Consolas", 10))
        self.console.pack(fill="both", expand=True, padx=8)
        self.entry = tk.Entry(root, bg="#222", fg="#eee", insertbackground="#eee", font=("Consolas", 11))
        self.entry.pack(fill="x", padx=8, pady=(4, 8))
        self.entry.bind("<Return>", self.on_enter)
        self.entry.focus_set()
        self.log("Type CLI commands below ('help' lists them).")

        root.protocol("WM_DELETE_WINDOW", self.close)
        root.after(20, self.poll)

    # -------------------------------------------------------- colour picker --
    def build_color_bar(self, root):
        """Pick one of the controller's colours and change it live (`set <name> #RRGGBB`)."""
        self.known_colors = {}  # name -> "#RRGGBB", learnt from the CLI's replies
        bar = tk.Frame(root, bg="#1e1e1e")
        bar.pack(fill="x", padx=8, pady=(0, 4))
        tk.Label(bar, text="Colour:", bg="#1e1e1e", fg="#ccc").pack(side="left")
        self.color_name = tk.StringVar(value=COLOR_NAMES[0])
        menu = tk.OptionMenu(bar, self.color_name, *COLOR_NAMES, command=lambda _n: self.show_swatch())
        menu.configure(width=11)
        menu.pack(side="left", padx=2)
        self.swatch = tk.Label(bar, text="  ?  ", width=10, relief="sunken", bg="#333", fg="#ccc")
        self.swatch.pack(side="left", padx=4)
        tk.Button(bar, text="Pick colour...", command=self.pick_color).pack(side="left", padx=2)
        tk.Button(bar, text="Refresh", command=lambda: self.send("colors")).pack(side="left", padx=2)
        tk.Button(bar, text="Dump for config.h", command=lambda: self.send("dump")).pack(side="left", padx=2)

    def show_swatch(self):
        value = self.known_colors.get(self.color_name.get())
        if value:
            r, g, b = (int(value[i:i + 2], 16) for i in (1, 3, 5))
            text_color = "#000" if r * 0.3 + g * 0.6 + b * 0.1 > 128 else "#fff"
            self.swatch.configure(text=value, bg=value, fg=text_color)
        else:
            self.swatch.configure(text="  ?  ", bg="#333", fg="#ccc")

    def pick_color(self):
        name = self.color_name.get()
        chosen = colorchooser.askcolor(color=self.known_colors.get(name), title=f"Colour: {name}",
                                       parent=self.root)
        if chosen and chosen[1]:
            self.send(f"set {name} {chosen[1].upper()}")  # the reply updates the swatch

    def note_color(self, line):
        m = COLOR_LINE.match(line)
        if m and m.group(1) in COLOR_NAMES:
            self.known_colors[m.group(1)] = "#" + m.group(2).upper()
            if m.group(1) == self.color_name.get():
                self.show_swatch()

    # ------------------------------------------------------------- commands --
    def send(self, command):
        self.log(f"> {command}")
        self.link.send(command)

    def on_enter(self, _event):
        command = self.entry.get().strip()
        self.entry.delete(0, "end")
        if command:
            self.send(command)

    def indicator(self, side):
        # The controller allows one indicator at a time: this cancels the other side
        # and ends hazards.
        self.show_hazard(False)
        self.send(f"{side} flash")

    def indicators_off(self):
        # Keep the brake held if the Brake button is on.
        mode = "on" if self.brake_on else "auto"
        self.show_hazard(False)
        self.send(f"left {mode}")
        self.send(f"right {mode}")

    def toggle_hazard(self):
        # Like the dash switch: the controller flashes both stop/turn inputs and its decoder
        # has to recognise the hazards (on the 3rd flash), exactly as with the real plug.
        self.show_hazard(not self.hazard_on)
        self.send(f"hazard {'on' if self.hazard_on else 'off'}")

    def show_hazard(self, on):
        """Latch the Hazard button down while the hazard switch is on."""
        self.hazard_on = on
        button = self.buttons.get("Hazard")
        if button:
            button.configure(relief="sunken" if on else "raised",
                             bg="#c86400" if on else self.button_bg)

    def toggle_halves(self):
        """Assembly aid: each string's left half red, right half green (latched while on)."""
        self.halves_on = not self.halves_on
        self.buttons["Halves"].configure(relief="sunken" if self.halves_on else "raised",
                                         bg="#2e7d32" if self.halves_on else self.button_bg)
        self.send(f"halves {'on' if self.halves_on else 'off'}")

    def toggle_brake(self):
        self.set_brake(not self.brake_on)

    def set_brake(self, on):
        if on != self.brake_on:
            self.brake_on = on
            self.send(f"brake {'on' if on else 'off'}")

    def toggle_drl(self):
        self.drl_on = not self.drl_on
        self.send(f"drl {'on' if self.drl_on else 'auto'}")

    def toggle_rev(self):
        self.rev_on = not self.rev_on
        self.send(f"rev {'on' if self.rev_on else 'auto'}")

    def all_auto(self):
        self.brake_on = self.drl_on = self.rev_on = False
        self.show_hazard(False)
        self.send("auto")

    # -------------------------------------------------------------- display --
    def log(self, text):
        self.console.insert("end", text + "\n")
        self.console.see("end")

    def colors(self, hexdata):
        # Frames arrive as sent to the LEDs (each string's maximum brightness applied).
        gamma = self.gamma.get()
        out = []
        for i in range(0, LED_COUNT * 6, 6):
            rgb = []
            for j in (0, 2, 4):
                v = int(hexdata[i + j:i + j + 2], 16) / 255
                # LEDs look much brighter at low duty than a screen at the same value
                rgb.append(round(255 * (v ** (1 / 2.2) if gamma else v)))
            out.append(tuple(rgb))
        return out

    def redraw(self):
        if self.raw["F"]:
            self.front.show(self.colors(self.raw["F"]))
        if self.raw["R"]:
            self.rear.show(self.colors(self.raw["R"]))

    def handle(self, line):
        if line.startswith("#S "):
            values = line[3:].split()
            if len(values) == len(STATUS_FIELDS):
                self.status = dict(zip(STATUS_FIELDS, values))
                self.front.set_swap(self.status["front_swap"] == "1")
                self.rear.set_swap(self.status["rear_swap"] == "1")
                self.show_state()
        elif line[:3] in ("#F ", "#R "):
            data = line[3:]
            if len(data) == LED_COUNT * 6:  # ignore lines garbled by the port
                self.raw[line[1]] = data
                self.dirty.add(line[1])  # painted in poll(): only the newest frame
        elif line.startswith("#"):
            pass  # partial frame line
        else:
            self.log(line)
            self.note_color(line)
            if "ready" in line and not self.emu_requested:
                self.request_emu()

    def show_state(self):
        s = self.status

        def side(name, ind, brk):
            if s[ind] == "1":
                return f"{name}: TURN"
            return f"{name}: BRAKE" if s[brk] == "1" else f"{name}: -"
        flags = [side("left", "ind_l", "brk_l"), side("right", "ind_r", "brk_r"),
                 "VEHICLE ON" if s["drl"] == "1" else "vehicle off",
                 "REVERSE" if s["rev"] == "1" else "",
                 f"max front {s['bright_f']} rear {s['bright_r']}",
                 "STARTUP" if s["booting"] == "1" else "",
                 "(real LEDs paused while typing)" if s["leds_paused"] == "1" else ""]
        self.state_text.set("   ".join(f for f in flags if f))

    def request_emu(self):
        self.emu_requested = True
        self.send("emu on")
        self.send("colors")  # fills the colour picker's swatches

    def poll(self):
        try:
            for _ in range(200):
                self.handle(self.link.lines.get_nowait())
        except queue.Empty:
            pass
        # Paint once per poll with the newest frame, so a slow redraw skips frames
        # instead of building up a backlog.
        for key in self.dirty:
            (self.front if key == "F" else self.rear).show(self.colors(self.raw[key]))
        self.dirty.clear()
        # No "ready" banner (e.g. board did not reset on connect): ask anyway.
        if not self.emu_requested and time.time() - self.started > 3:
            self.request_emu()
        self.root.after(20, self.poll)

    def close(self):
        try:
            self.link.ser.write(b"\nemu off\n")
        except serial.SerialException:
            pass
        self.link.close()
        self.root.destroy()


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--port", help="serial port, e.g. COM5 or /dev/ttyUSB0 (default: auto-detect)")
    parser.add_argument("--baud", type=int, default=BAUD)
    args = parser.parse_args()

    port = args.port or find_port()
    try:
        link = Link(port, args.baud)
    except serial.SerialException as e:
        sys.exit(f"Could not open {port}: {e}")

    root = tk.Tk()
    App(root, link)
    root.mainloop()


if __name__ == "__main__":
    main()
