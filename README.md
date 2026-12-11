# Jeep wreath controller

Arduino Nano (ATmega328) firmware that drives a front and a rear WS2811 wreath
(100 LEDs each) from the vehicle's 7-pin trailer plug.

| Wreath | Behaviour |
|--------|-----------|
| Front  | Warm white with a faint twinkle, dimmed while the tail lights/DRLs are on. Each half flashes amber (full brightness) with its indicator. |
| Rear   | Dim red with tail lights on, bright red when braking, white while reversing. Each half flashes with its indicator. Priority: indicator > reverse > brake > tail-light level. During hazards the whole wreath flashes the front's amber. Between flashes a half shows white when reversing, otherwise the tail-light level, so hazards flash through the reverse lights. |

At power-up both wreaths sparkle (a few sparkles, then many, then fully lit) and fade
into their normal look. Any brake or indicator signal skips the animation.

## Inputs

Optocoupled, `INPUT_PULLUP`, LOW = circuit energised. Pins are set in [src/config.h](src/config.h).

| Pin | Trailer circuit |
|-----|-----------------|
| D2  | Left stop/turn  |
| D3  | Right stop/turn |
| D4  | Reverse         |
| D5  | Tail / running lights ("DRL") |

A 7-pin plug has no separate brake wire: brake lights both stop/turn circuits
steadily, and an indicator flashes one of them. The firmware decodes this (see
[src/signals.h](src/signals.h)):

- one side changing on its own = indicator on that side
- both sides lit steadily = brake; with an indicator on, the steady side shows brake
- both sides flashing in sync at a steady rate = hazards. Each on and off time must match the
  previous one (within 15% / 40 ms) twice in a row, so hazards register on the third flash; the
  rear shows them from the first. Irregular flashing (pumping the brake) never counts, and any
  break in the rhythm (rate change, flashing stopping, brake held) ends hazards at once.
  Tolerances: `FLASH_JITTER_PCT`, `FLASH_JITTER_MIN_MS`, `FLASH_STEADY_PHASES` in `config.h`.
- simulated indicators (`left|right flash`) apply at once, with no decoding delay
- the simulated hazard switch (`hazard on`, the GUI's Hazard button) behaves like the real
  one: it flashes both stop/turn inputs in sync, starting with a full on phase, and the
  decoder above has to recognise it (third flash). Switching it off ends hazards the same
  way as the real flasher stopping

## Build

PlatformIO: `pio run -e nano` (or `nano_debug` to log signal changes from power-up).

## Tests

Unity tests run on the Nano itself (pass the port explicitly if Bluetooth serial ports exist):

```
pio test -e nano --upload-port COM8 --test-port COM8          # no wiring needed
pio test -e nano_inputs --upload-port COM8 --test-port COM8   # needs jumpers
```

| Suite | Covers |
|-------|--------|
| `test_signals` | brake/indicator/hazard decoding (simulated inputs and clock), overrides |
| `test_lights` | front/rear rendering rules, twinkle, startup animation, settings |
| `test_cli` | every command, bad input, CRLF and the typing pause |
| `test_led_output` | real `FastLED.show()` time and `millis()` correction, frame budget |
| `test_inputs` | real pins: jumper check, release filter, PWM-dimmed inputs, decoding real signals |

`test_inputs` needs four jumpers: D6→D2, D7→D3, D8→D4, D9→D5. It only pulls those pins
low (like an optocoupler), so it is safe with the controller board fitted.

RAM is tight: Unity keeps its strings in RAM on AVR, so keep assertion messages short.
`test_led_output` is a separate suite because `FastLED.show()` needs stack space.

## Serial CLI

500000 baud, LF line endings: `pio device monitor`. Type `help` for the full list.

```
left flash            simulate the left indicator (on|off|flash|auto); cancels a right flash
brake on              hold both stop/turn circuits on
hazard on             hazard switch: both sides flash, decoded like the real plug
drl on / rev on
auto                  back to the real inputs
set front_turn #FF5000   or   set brake 255 0 0
bright 180            maximum brightness of both strings (0-255)
bright front 120      ... or of one string (front|rear); every colour of that
                      string, including indicators and startup, scales with it
twinkle 60 12         depth, speed
swap front            if left/right halves are the wrong way round
dump                  print the current look as config.h #defines
```

Tweaks are live only; run `dump` and paste the output over the `DEF_` block in
[src/config.h](src/config.h) to keep them.

While a command is being typed the physical LEDs pause (up to 1 s), because
characters that arrive while the LEDs refresh are lost. Terminals that send a whole
line at once can lose characters; send a lone newline first, wait ~30 ms, then the line.

## Emulator

```
pip install -r tools/requirements.txt
python tools/wreath_emulator.py            # auto-detects the Nano, or --port COM5
```

Shows both wreaths live (front viewed from the front, rear from behind; LED 0 at the
top, running down the vehicle's left side first), the decoded signal state, buttons
to simulate signals, and a console for CLI commands. The stream format is described
in [src/emulator.h](src/emulator.h).

For a 3D view, with each wreath drawn as a semi-transparent forest-green torus and the LED
string wound around the tube:

```
python tools/wreath_visualizer.py --port COM8 --wraps 9
```

`--wraps` is how many turns the string makes around the tube. Drag to rotate, and
double-click to reset. LEDs on the far side of the tube show through the body, and lit
LEDs tint the greenery around them. Buttons and console are the same as the flat emulator,
except that Brake is momentary: it brakes only while you hold it down.
