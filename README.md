# Jeep wreath controller

Arduino Nano (ATmega328) firmware that drives a front and a rear WS2811 wreath
(100 LEDs each) from the vehicle's 7-pin trailer plug.

> [!WARNING]
> Use at your own risk. This project comes with no warranty and is not certified for road use.
> You are responsible for reviewing it, and for deciding whether it is legal where you drive and
> reliable enough for your use. See the [disclaimer](DISCLAIMER.md).

## Contents

- [Behaviour](#behaviour)
- [Inputs](#inputs)
- [Build](#build)
  - [LED colour-order calibration](#led-colour-order-calibration)
  - [Fitting the strings to the wreaths](#fitting-the-strings-to-the-wreaths)
- [Tests](#tests)
- [Serial CLI](#serial-cli)
- [Emulator](#emulator)
- [Use of AI](#use-of-ai)
- [License](#license)

## Behaviour

| Wreath | Behaviour |
|--------|-----------|
| Front  | Bright warm white while the vehicle is on (optional faint twinkle). Each half flashes amber with its indicator. |
| Rear   | Very dim red while the vehicle is on, red (75%) when braking, white while reversing (the outer 30% of the string, where its ends meet at the bottom, is dimmed to about 10% to cut glare in the backup camera). Each half flashes with its indicator. Priority: indicator > reverse > brake > base level. During hazards the whole wreath flashes the front's amber. Between flashes a half shows white when reversing, otherwise the base level, so hazards flash through the reverse lights. |

The trailer plug's +12 V feed is live even with the vehicle off, so the controller is always
powered. The **tail/DRL input means "vehicle on"**: when it comes on, the startup animation
plays and the wreaths take their colours (`front`, `rear`). While it is off **no light comes
on at all**: brake, indicators, hazards (e.g. the lock flash), reverse and a replayed startup
animation are all suppressed.

When the vehicle comes on both wreaths sparkle (a few sparkles, then many, filling in to 75%),
twinkle at 75% for a second, grow to fully lit, then fade into their normal look. An indicator
(or hazards, once recognised) skips the animation; the brake does not.

## Inputs

Optocoupled, `INPUT_PULLUP`, LOW = circuit energised. Pins are set in [src/config.h](src/config.h).

| Pin | Trailer circuit |
|-----|-----------------|
| D5  | Left stop/turn  |
| D7  | Right stop/turn |
| D9  | Tail / running lights ("DRL"): on = vehicle running |
| D11 | Reverse         |

LED data: D3 front wreath, D4 rear wreath.

A 7-pin plug has no separate brake wire: brake lights both stop/turn circuits
steadily, and an indicator flashes one of them. The firmware decodes this (see
[src/signals.h](src/signals.h)):

- one side changing on its own = indicator on that side
- both sides lit steadily = brake; with an indicator on, the steady side shows brake
- both sides flashing in sync like the vehicle's flasher = hazards, from the third flash
  (`FLASH_HAZARD_LOCK`). The Jeep's trailer outputs copy the flasher only about every 100 ms,
  so each edge arrives 0-125 ms late, a different amount each flash. The decoder fits a steady
  flasher (period and on time from `config.h`) to the rising and falling edges, each allowed
  to be up to `FLASH_LAG_MS` late. An edge off the fit, or an overdue one (flashing stopped,
  brake held), ends hazards at once. Brake pumping close to the flasher's own tempo can still
  pass; a higher `FLASH_HAZARD_LOCK` makes that rarer but hazards slower to show.
- once the flashing is fitted (hazards, or a single indicator from its second flash), the
  wreath flashes from the fit rather than the late input, so it keeps time with the lamps
  Settings: `FLASH_PERIOD_MS`, `FLASH_ON_MS`, `FLASH_LAG_MS`, `FLASH_HAZARD_LOCK`, `FLASH_INDICATOR_LOCK` in `config.h`.
- simulated indicators (`left|right flash`) apply at once, with no decoding delay
- the simulated hazard switch (`hazard on`, the GUI's Hazard button) behaves like the real
  one: it flashes both stop/turn inputs in sync, starting with a full on phase, and the
  decoder above has to recognise it (third flash). Switching it off ends hazards the same
  way as the real flasher stopping

## Build

PlatformIO: `pio run -e nano` (or `nano_debug` to log signal changes from power-up, or
`nano_quiet` for no serial activity at all: no CLI, logging or emulator, config.h defaults only).

### LED colour-order calibration

If colours come out wrong (e.g. warm white looks blue or green), flash the calibration
build: `pio run -e nano_calibrate -t upload`. The first six LEDs of both strings show
1 red, 2 green, 3 blue. Count the LEDs of each colour: the colour with 1 LED is the first
letter of the order, 2 the second, 3 the third (1 blue, 2 red, 3 green = `BRG`). Set
`LED_COLOR_ORDER` in [src/config.h](src/config.h) to that, then flash `nano` again.

### Fitting the strings to the wreaths

`halves on` (or the emulator's **Halves** button) lights each string's left half red and
its right half green (port and starboard), on both wreaths, so each half can be laid on
the right side of its wreath. It follows `swap`, so it also confirms that setting. It
shows even with the vehicle off and is not saved: `halves off`, or power-cycle, to end it.

## Tests

Unity tests run on the Nano itself (pass the port explicitly if Bluetooth serial ports exist):

```
pio test -e nano --upload-port COM8 --test-port COM8          # no wiring needed
pio test -e nano_inputs --upload-port COM8 --test-port COM8   # needs jumpers
```

| Suite | Covers |
|-------|--------|
| `test_signals` | brake/indicator decoding (simulated inputs and clock), overrides |
| `test_flasher` | hazard detection and flash timing (the flasher fit), rhythmic braking |
| `test_lights` | front/rear rendering rules, twinkle, vehicle on/off, assembly aid, settings |
| `test_lights_boot` | startup animation, per-string maximum brightness |
| `test_cli` | colour, brightness and settings commands, bad input |
| `test_cli_signals` | CLI signal commands: overrides, indicators, hazard switch |
| `test_cli_typing` | CLI line editing, CRLF and the LED pause while typing |
| `test_led_output` | real `FastLED.show()` time and `millis()` correction, frame budget |
| `test_inputs` | real pins: jumper check, release filter, PWM-dimmed inputs |
| `test_inputs_decode` | real pins: decoding real signals (brake, indicators, hazards, reverse, tail) |

`test_inputs` and `test_inputs_decode` need four jumpers: D6→D5, D8→D7, D10→D9, D12→D11. It only pulls those pins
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
halves on             assembly aid: each string's left half red, right half green
                      (after swap), even with the vehicle off; `halves off` to end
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

## Use of AI

Software in this project was written with the support of AI tools. Keep this in mind when
reviewing it for your own use, as described in the [disclaimer](DISCLAIMER.md).

## License

[MIT](LICENSE). See also the [disclaimer](DISCLAIMER.md).
