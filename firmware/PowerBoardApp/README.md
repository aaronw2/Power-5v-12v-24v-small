# PowerBoardApp

Application firmware for the **Power-5v-12v-24v-small** board (ESP32-S3,
USB-C PD input, 5 V / 12 V / 36 V rails, 4 fan outputs, 4 motor outputs).

- Web page and **JSON API** (for Android and iPhone apps) on the board's
  own Wi-Fi access point, and **over Bluetooth LE** (the same page in
  Chrome or Bluefy, with Web Bluetooth).
- **Expressions:** short scripts started by buttons on J205, for faces
  such as a snarl (motors, fans, fan speed and eye effects).
- **Menu on the USB Serial/JTAG port** (the "JTAG UART"), including the
  access point name and password.
- Fan groups and motors on and off, rail voltages, current and
  temperature limits, readings of voltages, currents and temperature
  (the board's TMP102 and the ESP32-S3's own sensor).
- **Status LED** green / yellow / red / blinking red; **eye LEDs** with
  colour, brightness, effects (throb, blink, rainbow, flicker, fire),
  speed and random colours, on configurable pixels of the LED chain.
  The eyes dim in low light when the light sensor board is plugged into
  J202, and the colour maths is gamma-correct, so colours keep their hue
  at any brightness.
- USB-C PD details: contract, charger offers, VBUS; change the voltage.
- **Firmware updates with a primary and a backup copy** and automatic
  rollback.
- **Watchdogs** that switch everything off, and a **safety monitor on the
  RTC co-processor (ULP)** that works even if the main program stops.
- A **problem log in flash**: faults, warnings, failures and restarts
  after a crash, kept across restarts until cleared.

Screenshots of the page, made with a simulated board, are in
[`screenshots/`](screenshots): [computer](screenshots/desktop.png),
[phone](screenshots/phone-top.png) ([whole page](screenshots/phone.png)),
[a short circuit](screenshots/fault.png),
[the expression editor](screenshots/expression-editor.png) and
[the Bluetooth copy before it connects](screenshots/bluetooth-connect.png)
and [the problem log](screenshots/problem-log.png).

> **Not tested on hardware yet.** No board has been made. It compiles
> without warnings (`-Wall -Wextra`) for `esp32:esp32:esp32s3-power-small`
> on arduino-esp32 4.0.0; the first power-up should be on a bench supply
> with nothing connected to the outputs.

## Building

| Setting       | Value                                                     |
|---------------|-----------------------------------------------------------|
| Board         | ESP32S3 Power Small 5V/12V/36V (`esp32s3-power-small`)    |
| USB Mode      | Hardware CDC and JTAG (the menu needs it)                 |
| Partitions    | the board default, `app3M_fat9M_16MB` (two 3 MB app slots) |
| Libraries     | ArduinoJson 7, BLE (in the core), and `../libraries` (CYPD3177, DRV81646, FanControl, LM51261A, TPS55289) |

```sh
arduino-cli compile --fqbn esp32:esp32:esp32s3-power-small \
  --libraries ../libraries PowerBoardApp
```

The first upload goes over USB. After that, use the web page, the API or
the Arduino IDE network port (see [Firmware updates](#firmware-updates)).

## First connection

1. Power the board. It starts an access point named **`PowerBoard-XXXX`**
   (the last 4 hex digits of its MAC address), password **`powerboard`**.
2. Join it and open **http://192.168.4.1/** or **http://power-board.local/**.
3. **Change the access point password**, the update password and the
   **Bluetooth passkey** (default `123456`): Wi-Fi and Bluetooth sections
   of the page, or menu 8 on the USB port.

The board can also join a home network ("Also join network"). Anyone on
that network can then reach the page, so only do it on a network you
trust. If the network isn't found within 15 s, the board stays an access
point only and tries again every 5 minutes while nobody uses the access
point.

## Bluetooth

The board also offers the JSON API over Bluetooth LE, under the access
point's name. The same web page works over it, in a browser with **Web
Bluetooth**: Chrome on Android, Windows, macOS, Linux and ChromeOS, or
**Bluefy** on iPhone and iPad (Safari has no Web Bluetooth).

1. On the board's Wi-Fi, open the page and use **save this page**
   (Bluetooth section) to get `PowerBoard.html`. The page is one file.
2. Browsers only allow Bluetooth to pages from **https** or a local file,
   not to `http://192.168.4.1/`. Put the file on any https site (GitHub
   Pages, for example), or open it as a file in Chrome on a computer.
3. Open it, press **Connect by Bluetooth** and choose the board. The first
   time, the phone asks for the **passkey** and pairs; it is remembered.

- Everything on the page works the same, except **firmware uploads, which
  need Wi-Fi**. Confirming a firmware and starting the backup work (with
  the update password).
- Every request needs a paired, encrypted link. Changing the passkey or
  **Forget paired phones** removes every pairing. Up to 3 phones at once.
- When a phone disconnects, an expression it held with Run lets go.
- Apps: service `b19e0001-bb64-4a26-b949-c9070859f878`. Write requests to
  `…0002…` (write with response, any piece size) and subscribe to
  `…0003…` (notify). A request is one line of JSON,
  `{"id":7,"m":"POST","p":"outputs","b":{"id":3,"on":true}}` + `\n`
  (`m` GET or POST, `p` the API path, `b` the body, `pw` the update
  password for the firmware calls). The answer is one line,
  `200 7 {"ok":true}` + `\n` (HTTP status, the request's id, the JSON),
  in notifications of MTU-3 bytes. One request at a time per phone.

## Status LED

| LED                 | Meaning                                                  |
|---------------------|----------------------------------------------------------|
| dim white           | starting                                                 |
| green               | everything is fine                                       |
| yellow              | warning: current or temperature getting high, blower stalled, charger without PD |
| red                 | failure: a limit tripped, a chip doesn't answer, a watchdog restart |
| **blinking red**    | **short circuit** (output, 12 V or 36 V rail)            |
| cyan                | firmware update running                                  |

Faults that switched something off stay until they are **cleared** (web
page, `POST /api/v1/faults/clear`, menu 9, or hold the BOOT button for 2 s).
Warnings go away by themselves.

The status LED is pixel 0 (D201) by default. If a second status LED is
added inside the head at the start of the eye chain, set the **status LED
pixels to `0,1`** and the **eye pixels to `2,3`** (Settings on the page,
menu 5, or `{"leds":{"status":[0,1],"eyes":[2,3]}}`). Up to 4 of each.

## Outputs and rails

| Outputs     | Connectors | Driver | Supply              |
|-------------|------------|--------|---------------------|
| 1-4 "fans"  | J501-J504  | U501   | 12 V rail (VM1)     |
| 5-8 "motors"| J505-J508  | U502   | 36 V rail (VM2)     |

- Switching an output on switches its rail on first; outputs start one
  at a time, 0.25 s apart, after the rail has settled.
- **The motors also need the 12 V rail.** The DRV81646s have no logic
  supply of their own: U501 runs from +12V (VM1) and passes the SPI frames
  on to U502. The firmware sends nothing on the chain until the INA3221
  measures at least 5 V on +12V (VM lockout: 4.45 V at most). That
  includes the start-up clear, the watchdog interrupt and the ULP. Turning
  12 V off turns every output off.
- **12 V rail:** 6-12 V, current limit 2 A in the converter. Keep it at
  1.5 A or less continuous.
- **36 V rail:** 6-36 V, or 0 for the resistor setting (36 V). A boost
  converter can't go below its input: with a 20 V charger, settings below
  20 V give about 20 V. **With the rail off, VM2 still sits at the USB-C
  voltage** through the boost diode. The 36 V rail's own voltage isn't
  measured; its **input current** is (below).
- **36 V input current:** INA3221 channel 3 across R402 (10 mΩ), the
  converter's input sense resistor between VBUS and VBUS_S. It also gives
  the USB-C voltage. The motors' current at 36 V is about the input
  current × USB-C voltage ÷ 36 V × 0.94. The converter limits its average
  input to about 3.0 A by itself (R405; 2.3–3.7 A over its tolerances).
- **5 V rail:** feeds the eyes, the status LED and J204. The ESP32 runs
  from its own 3.3 V supply, so turning 5 V off doesn't stop it.
- The board's total input current isn't measured: only the 36 V
  converter's share is.

## Expressions (buttons on J205)

An expression is a short script: switch outputs, wait, hold while a
button stays pressed, set the eyes and the fan speed. Up to 8, each
started by one of the 4 buttons on J205, by Run on the page (hold it as
you would hold the button), by the API or by the console.

**Buttons.** J205 pins 2-5 (GPIO3-6) are buttons 1-4, each to GND (pin
6); pin 1 is 3.3 V. They use the ESP32's pull-ups and are debounced
(30 ms). A button held at power-up is ignored until it has been let go.

**Example: a snarl.**

```
# Hold the button to snarl
eyes throb red fast
on Motor 1
wait 500ms
on Motor 2
hold                # while the button stays pressed (60 s at most)
eyes normal fade 300ms
off Motor 2
wait 500ms
off Motor 1
```

| Command | Does |
|---|---|
| `on Motor 1, Motor 2` (`start`) | outputs on: their name, 1-8, J501-J508, `fans`, `motors` or `all` |
| `off Motor 1` (`release`) | outputs off |
| `toggle Fans 1` | on if it is off, off if it is on (a fan group on one button) |
| `wait 500ms` (`delay`, `pause`) | wait: `500`, `500ms`, `1.5s`, `2 min`; 10 min at most |
| `hold` | wait while the button stays pressed, 60 s at most: `hold 10s`, `hold forever` |
| `wait press` | wait for the next press of the button (60 s at most, or a time, or `forever`) |
| `eyes throb red fast` | the eyes: an effect, colours, brightness, speed, fade (below) |
| `eyes normal fade 300ms` | back to the eyes' own settings; `eyes off` |
| `fan speed 75%` | all fan groups: 50-100 % (6-12 V on the 12 V rail) |
| `fan speed up 10%`, `fan speed down` | faster or slower (10 % if no step) |
| `fan speed cycle 60% 80% 100%` | the next step at each press, slowest first (2-6 steps) |
| `repeat 3` … `next` | repeat: `repeat 3 times`, `repeat forever`, `repeat while held [limit]`; `end repeat`, `endrepeat` |
| `end` | the end (not needed) |
| `# note`, `// note` | a comment |

**Eyes** in an expression: `eyes [effect] [colour [colour 2]] [N%]
[speed] [fade T]`.

- Effects: `steady`, `throb` (breathing), `blink`, `rainbow`, `flicker`
  (a candle), `fire` (each eye on its own). Throb and blink take a second
  colour to go between.
- Colours: `red`, `orange`, `yellow`, `green`, `cyan`, `blue`, `purple`,
  `pink`, `white` and more, or `#ff8000`. `random` (both the same) or
  `random each` (a different colour for each eye, at least 60° apart on
  the colour wheel).
- Speed: `slow`, `medium`, `fast`, `speed 1-100`, or a time such as
  `2s` (one throb, blink or flicker period). Speed 1 is 8 s, 50 is about
  1 s, 100 is 0.125 s. A rainbow goes round once in 4 periods.
- `50%` is the brightness; `fade 300ms` blends from what the eyes show.

The page's **Check** button and `POST scripts/check` find mistakes and
name the line.

**How they run.**

- A press starts the expression; while it runs, a press goes to its
  `wait press`. Letting go ends its `hold`.
- Up to 4 run at once. Each button starts one expression.
- **Stopping early** (Stop, a short or failure, All off, Emergency stop, a
  firmware update, editing or deleting it) switches off the outputs it
  switched on and gives the eyes back their own settings. Ending normally
  leaves things as they are (a toggle stays toggled).
- `hold` and `wait press` give up after 60 s unless told otherwise, so a
  stuck button can't hold the motors on. `repeat forever` and `repeat
  while held` must contain a wait.
- Outputs an expression switches are not logged and not switched back on
  at power-up. **The fan speed is the 12 V rail voltage** (the fans are
  2-wire, on/off switches), so it applies to every fan group, and a speed
  set by an expression lasts until the next restart; the 12 V setting
  stays as saved.
- Saved on the FAT partition (`/expressions.json`). The first start loads
  five examples (snarl, fan group toggle, fan speed steps, rainbow while
  held, random eyes), with no buttons assigned.

The language is plain C++ in `script_lang.*` with a test on the
computer:

```sh
g++ -std=c++17 -Wall -Wextra -o script_test test/script_test.cpp script_lang.cpp && ./script_test
```

## Dimming in low light (light sensor on J202)

The light sensor board (VEML7700 at 0x10, see the board README §3, J202)
is optional and may be plugged in or out at any time. The firmware looks
for it every 5 s while it's missing, and the event log says when it
appears (`light sensor found on J202 (VEML7700)`) or stops answering
(three readings in a row). Plugging it in while the board runs works,
but the board's I²C bus is shared, so a connector that wiggles can
disturb a reading of the other chips for a moment.

With the sensor, the eyes' light follows the room:

| Light | Eyes |
|---|---|
| at or above **full light from** (200 lx) | their own brightness |
| between | in even steps of log(lux), the way the eye sees it |
| at or below **dark at or below** (5 lx) | **eye light in the dark** (25 %) of their light |

- **Slow:** a change takes about a second (time constant 0.3 s: 90 %
  after 0.7 s, 96 % after 1 s), so passing a lamp doesn't make the eyes
  jump.
- **Without the sensor**, or when it's unplugged, the eyes go back to
  their own brightness, just as slowly.
- **The status LEDs** dim the same way unless "status LEDs too" is off.
- **Settings:** page Settings, console menu 5 (`a` on/off, `d` levels,
  `l` status LEDs), `eyes auto on|off`, or
  `{"ambient":{"on":true,"darkLux":5,"brightLux":200,"darkPct":25}}`.
- The sensor reads 0.0336 lx per count (gain ×2, 100 ms), up to about
  2200 lx (datasheet 84286 rev 1.8, p.9): more than enough for dimming,
  where only the dark end matters.

**Colours and gamma.** A colour such as `#00A0FF` is coded like a screen
colour (sRGB), but the LEDs' PWM is linear in light. The firmware works
in light (gamma 2.2, `LED_GAMMA` in config.h): brightness, dimming,
fades and effects scale light, and only the last step turns the colour
into PWM. A power law scales red, green and blue alike, so a colour keeps
its hue as it dims, and the LED shows what the colour picker shows. The
brightness settings are shares of the full light, as before: 40 % gives
40 % of the light, which looks about two thirds as bright. At very low
light the LEDs' 256 steps per colour limit how exactly the hue holds:
`test/run_light_test.sh` checks the ratios stay within 0.02 (0.013
measured) while the brightest channel has 20 steps or more.

## Eye effects

The eyes' own settings (page, API `POST eyes`, console `eyes …`) also
have an **effect** (`steady`, `throb`, `blink`, `rainbow`, `flicker`,
`fire`) and a **speed** (1-100), and **random colours**: the same for
both eyes or a different one for each. An expression's look takes over
while it runs and gives way to any change made by hand.

## Protection

Checked every 100 ms, and at once when a fault pin interrupts (see
[Tasks, interrupts and I2C](#tasks-interrupts-and-i2c)). The chips also
protect themselves in hardware within microseconds: the DRV81646 limits
each channel's current and shuts a channel down when it overheats, and the
converters have their own current limits. The firmware's job is to switch
the rail or output off, keep it off and report it.

| What                                     | Action                          | LED |
|------------------------------------------|---------------------------------|-----|
| DRV81646 channel fault (short or overheating) | that output off, latched   | blinking red |
| 12 V short (converter SCP, or over the limit with the voltage collapsed) | 12 V off, every output off | blinking red |
| 36 V peak current limit                  | 36 V off, motors off            | blinking red |
| 36 V input over its limit with the converter off (a short on +36V: VBUS reaches it through L401 and the high-side FET's diode) | motors off; only unplugging stops the current | blinking red |
| 36 V input over its limit                | 36 V off, motors off            | red |
| 5 V short                                | 5 V off; tried once more after 1 s | blinking red |
| 12 V or 5 V over its current limit       | that rail off                   | red |
| 12 V overvoltage or converter current limit | 12 V off                     | red |
| 36 V converter fault (OVP, UVP, thermal, ...) | 36 V off                   | red |
| board at the "motors off" temperature    | 36 V off                        | red |
| board at the "everything off" temperature | 12 V and 36 V off              | red |
| ESP32 chip at its "motors off" temperature | 36 V off                      | red |
| a chip not answering, a rail out of range | (nothing switched)             | red |
| average current over the warning         |                                 | yellow |
| board or ESP32 chip temperature over the warning (a hot chip also runs the blower at full speed), blower stalled, 36 V input limit | | yellow |
| the ESP32 chip's sensor can't be read    | (nothing switched)              | yellow |
| 36 V input over the charger's current, or over 0.3 A with the converter off (a load on J401) | | yellow |

Defaults: 12 V warning 1.5 A, limit 1.9 A; 5 V warning 3.0 A, limit
3.6 A; 36 V input warning 2.5 A, limit 4.0 A (above the converter's own
3.0 A, so it only catches what the converter can't limit); temperature
warning 50 °C (122 °F), motors off 65 °C (149 °F),
everything off 75 °C (167 °F); ESP32 chip warning 70 °C (158 °F),
motors off 75 °C (167 °F). Current limits act on a single 1.1 ms
reading (INA3221 critical alert), warnings on the average.

**The ESP32 chip temperature.** The ESP32-S3-WROOM-1-**N16R8** (with
octal PSRAM) is rated for −40 to 65 °C (−40 to 149 °F) air around the
module, not 85 °C (ESP32-S3-WROOM-1 datasheet v1.8, Tables 1-1 and 6-2).
`loop()` reads the chip's own sensor every 0.5 s through the ESP-IDF
driver, set to its 20 to 100 °C (68 to 212 °F) range, which reads within
2 °C (4 °F). The sensor measures the chip itself, which runs warmer than
the air around the module by its own heat (ESP32-S3 datasheet v2.2,
4.2.2.2). The default limits assume about 10 °C (18 °F) of that. Measure
it on the first board (test plan, 8.12) and set the warning to 60 °C
(140 °F) plus it and "motors off" to 65 °C (149 °F) plus it. The warning
ends 3 °C (5 °F) below its limit. The ULP safety monitor doesn't see this
sensor: it watches only the TMP102's ALERT pin.

## Tasks, interrupts and I2C

| Task | Core | Priority | Does |
|---|---|---|---|
| `loop()` (Arduino loop task) | 1 | 2 | protection, outputs, LEDs, USB console, settings, firmware trial |
| `web` | 1 | 1 | Wi-Fi, web page, JSON API, firmware upload, Arduino IDE port, saving expressions |
| `ble` | 1 | 1 | the JSON API over Bluetooth: runs requests, sends replies, changes the stack's settings |
| NimBLE host (ESP-IDF) | 0 | high | Bluetooth; its callbacks only pass requests to `ble` |
| Wi-Fi, lwIP, mDNS (ESP-IDF) | 0 | high | the radio and the network stack |
| ULP (RTC co-processor) | - | - | safety monitor, every 100 ms |

- **Why two tasks.** The web server waits up to 5 s for a slow client
  (`HTTP_MAX_*_WAIT` in the core), and an Arduino IDE upload runs for many
  seconds. In `loop()` that would stop the protection and the safety
  heartbeat (1.5 s): a phone on a weak link could cut the power. In its own
  task, the web server can wait as long as it likes.
- **Shared state.** `AppLock` (a recursive mutex) guards everything the two
  tasks share. `loop()` holds it for each pass; the web task holds it only
  while it calls the app, never while it waits for or sends to a client.
  The longest hold is about 0.15 s (switching 12 V on). A USB-PD request
  takes seconds, so the web task only queues it and `loop()` runs it.
- **Interrupts.** The fault pins only set a flag and wake `loop()`, which
  then reads the chips over I2C or SPI (an interrupt can't). `loop()`
  sleeps at most 2 ms between passes, so a fault is handled within a few
  milliseconds, also while the web task is busy (`loop()` has the higher
  priority).

| Pin | Signal | Interrupt |
|---|---|---|
| GPIO16 | DRV81646 nFAULT and INA3221 alerts (shared) | yes |
| GPIO21 | TPS55289 FB/INT (12 V), about 2.85 V high through R301/R302. **No internal pull-up:** the pin may not go 0.3 V above the chip's VCC, which is off with 12 V. It reads low while 12 V is off, so it is read and its interrupt armed only while 12 V is on | yes, while 12 V is on |
| GPIO17 | LM51261A nFAULT (36 V) | yes |
| GPIO18 | TPS552892 power good (5 V) | yes |
| GPIO48 | CYPD3177 HPI_INT (USB-PD events) | yes |
| GPIO9 | TMP102 ALERT | read by the ULP every 100 ms, and every 0.5 s by `loop()` |
| GPIO47 | blower tachometer | yes (counts pulses) |

- **I2C** (GPIO1/2, 100 kHz: CYPD3177, TMP102, INA3221, TPS55289,
  LM51261A) is used only by the main processor: by `loop()`, or by the web
  or `ble` task while it holds `AppLock`, so never by two at once. The ULP doesn't
  use I2C. It watches the TMP102's ALERT pin, which the sensor drives by
  itself, and switches pins through the RTC IO mux. A ULP on the same bus
  could interrupt a transfer from the main processor halfway and lock the
  bus up.

## Watchdogs and the ULP safety monitor

Three layers, each working even if the one before fails:

1. **Task watchdog (5 s).** If `loop()` stops, its interrupt sends one
   "all outputs off" SPI frame to the DRV81646 chain (only while +12V is
   up: a word in RTC memory, kept current by the firmware), switches 36 V, 12 V
   and 5 V off and holds the enables low through the RTC IO mux, then the
   chip resets.
2. **ULP safety monitor.** A small program on the RTC co-processor runs
   every 100 ms, independent of the main CPUs. It cuts the power the same
   way (DRV frame, then the rails) if:
   - the main program's heartbeat stops for 1.5 s (5 V goes off too), or
   - the TMP102 ALERT pin is low for 3 readings in a row. ALERT is set to
     the "everything off" temperature, so the board shuts 12 V and 36 V
     down even if the firmware's own check fails.

   The ULP keeps running through a crash or a watchdog reset, so the
   rails stay off until the new start-up takes over.
3. **RTC watchdog (about 10 s).** Resets the whole chip if the program
   and the task watchdog both stop.

After a watchdog restart, a crash, a brown-out or a ULP trip, the board
starts with **every output off and the LED red**, and does not switch the
saved outputs back on. At every start it also switches 12 V on briefly
to tell U502 "all off", because U502 can keep its outputs through a reset
(VM2 stays at the USB-C voltage).

The emergency stop (`POST /api/v1/estop`, menu 9, the red button on the
page) does the same as a trip, until faults are cleared.

The DRV81646 chain uses the ESP32's hardware SPI (FSPI on GPIO10-13,
1 MHz). Only the two emergency paths clock their one frame by hand: the
SPI driver can't be used from an interrupt, and the ULP has no access to
the SPI peripheral.

That frame is `0x09` for each chip (all channels off, write, parity by the
datasheet's formula). The DRV81646 datasheet contradicts itself on parity
(SLVSI23A 6.4.3.1: the formula and TI's EVM code give `0x9E` for its own
example, the worked example says `0x9C`), so every start-up checks it. The
"all off" write is followed by a read, whose SPISTAT bit says whether the
chips accepted it. If not, the LED stays red with "start-up: output
drivers rejected the all off frame". For SPISTAT to work, MOSI must idle
high; `boardBegin()` sets that (the core's `SPI.begin()` leaves the S3's
MOSI idling low).

## Problem log

Problems are kept on the FAT partition, so they survive a restart, a
crash and a power cut, until they are cleared: the page's **Problem log**
section (with **Clear the problem log**), `GET problems` and
`POST problems/clear`, or the console (`problems`, `problems clear`, menu
9). The event log below it on the page keeps everything since the last
start, in RAM only.

| Kept | Kind |
|---|---|
| Every latched fault: shorts, overcurrent and overvoltage trips, over-temperature, a safety-monitor power cut, an emergency stop | `short`, `fail` |
| A restart after a crash, a watchdog or a safety trip ("restarted after task watchdog: outputs left off") | `fail` |
| A condition as it appears (from 5 s after the start, when the chips have started): current or temperature high, a chip not answering, the blower stalled, no PD | `warn`, `fail` |
| A failed action: a rail or PD request, a firmware upload or self-test, an expression that can't start, fails or hits its time limit, Wi-Fi or Bluetooth not starting, a wrong Bluetooth passkey, a file that can't be saved | `error`, `warn` |

- Each entry has the start it happened in (the board counts its starts),
  the time since that start and, when known, the date. The board has no
  clock: the page sends it the phone's time when it opens, and problems
  of that start get their date from it.
- **Flash wear:** the web task writes the file, never `loop()`. The same
  warning (its text without the numbers) is kept again after 10 min at
  the soonest, with a count of the times in between, and at most 60
  problems an hour are kept (the rest are counted). Latched faults are
  kept every time, within that hourly limit.
- The file (`/problems.log`, one JSON object a line) starts again past
  32 KB, about 250 problems; the one before is kept as `/problems.old`.
  The page and the API show the newest 100, the console the newest 50.
- A problem just before a deliberate restart (a firmware rollback, a
  restart command) is written first. A crash can lose the last few
  milliseconds; the restart after it is kept.
- Without a FAT partition the log holds this start's problems in RAM
  only, and the page says so.
- Each line starts with its newline, so a line cut short by a power cut
  stays apart from the next one; it is skipped when reading.
- `test/run_problems_test.sh` tests it on the computer (repeats, the
  hourly limit, clearing, a full file, a failed write, a cut line).

## Firmware updates

The flash holds two firmware slots, app0 and app1. The running one is the
**primary**; the other keeps the previous firmware as the **backup**.

1. An update is written into the backup slot and checked: size, image
   format and the SHA-256 the build appends. Every output is switched off
   first.
   The board keeps protecting itself during the upload: it runs in the web
   task, and `loop()` goes on. Nothing can be switched on until it ends.
2. The board restarts into the new firmware **on trial**.
3. If the self-test passes for 30 s (temperature sensor, current monitor
   and PD controller answer, ULP monitor running), the new firmware
   **confirms** itself and becomes the primary.
4. If it crashes, hangs (watchdog) or is restarted before that, the
   bootloader **rolls back** to the previous firmware. If the self-test
   still fails after 2 minutes, it rolls back too.

The previous firmware stays in its slot until the next update, so it can
be started again by hand ("Start backup firmware", menu 0 → 4,
`POST /api/v1/firmware/backup`). An update is refused while the running
firmware is still on trial, because it would overwrite the only good copy:
confirm it first.

Ways to update (user **`admin`**, the update password, default
`powerboard`):

- **Web page:** Firmware section. Use the `.bin` from Sketch → Export
  Compiled Binary (`PowerBoardApp.ino.bin`, not `merged.bin`).
- **Arduino IDE:** the network port `power-board`.
- **Any HTTP client:**

  ```sh
  curl -u admin:powerboard -H 'Content-Type: application/octet-stream' \
       --data-binary @PowerBoardApp.ino.bin http://192.168.4.1/api/v1/firmware
  ```

## Console menu (USB Serial/JTAG)

Open the board's USB port in any terminal (Arduino Serial Monitor,
`screen /dev/ttyACM0`, PuTTY; the baud rate doesn't matter) and press
Enter.
To try the menus without a board, open
[`test/PowerBoardTest-console.html`](../../test/PowerBoardTest-console.html)
in a browser and choose its PowerBoardApp tab.

```
Power board 1.0.0 - type a number, or ? for commands
  1 Status                 6 Case blower
  2 Outputs (fans, motors) 7 USB-C power (PD)
  3 Rails and voltages     8 Wi-Fi and Bluetooth
  4 Limits                 9 Faults, safety and log
  5 Eyes and LEDs          0 System and firmware
```

Menu 9 also shows and clears the problem log.
Menu 8 sets the **access point name and password**, a network to join,
the update password and the **Bluetooth** passkey, switches Bluetooth on
or off, forgets paired phones, and can show the passwords. Menu 5 has the
eye effect, speed and random colours; `expr` lists the expressions. `b`
goes back.

Commands that work from any menu:

| Command                         | Does                                   |
|---------------------------------|----------------------------------------|
| `s`, `status`                   | status                                 |
| `out 3 on`, `fans off`, `motors on`, `alloff`, `estop` | outputs        |
| `rail 12 on`, `v12 11.5`, `v36 24` | rails and voltages                  |
| `eyes on`, `eyes #ff2000`, `eyes bright 30` | eyes                       |
| `eyes effect throb`, `eyes speed 70`, `eyes random each` | eye effect, speed, random colours |
| `eyes auto on`, `eyes auto off` | dim the eyes in low light (light sensor on J202) |
| `expr`, `expr show 1`, `expr run 1`, `expr stop` | expressions (stop = all) |
| `expr edit 1` (`expr edit new`), `expr button 1 2`, `expr delete 1` | edit: paste the lines, end with a line holding only `.` |
| `ble on`, `ble passkey 482913`, `ble forget` | Bluetooth                    |
| `ap name Tail-Power`, `ap pass <password>` | access point                |
| `clear`, `log`                  | clear faults, event log                |
| `problems`, `problems clear`    | problem log in flash, clear it (asks first) |
| `pd 9`                          | ask the charger for 9 V (0 = SW101)    |
| `fw`, `confirm`                 | firmware slots, confirm a new firmware |
| `json status` (`config`, `info`, `log`, `firmware`) | as JSON            |
| `json {"limits":{"i12WarnMa":1200}}` | change settings, same JSON as the API |
| `save`, `reboot`                | save now, restart                      |

## JSON API (version 1)

Base URL `http://<board>/api/v1/`. Boards announce themselves over mDNS
as `_powerboard._tcp` (TXT `api=/api/v1`, `version=…`) and as
`power-board.local`. The same calls work over Bluetooth (see
[Bluetooth](#bluetooth)); `api.cpp` serves both.

- Every `POST` needs **`Content-Type: application/json`** (an empty body
  is `{}`). This keeps other web pages from sending commands (no CORS is
  allowed). Native apps aren't affected.
- Answers are JSON. Commands answer `{"ok":true}` or
  `{"ok":false,"error":"text"}` with status 400 (bad request), 401 (wrong
  update password), 409 (refused, e.g. too hot) or 415 (wrong content
  type).
- Firmware calls need HTTP basic auth (`admin` and the update password);
  over Bluetooth, `pw` in the request.
- Settings changed through the API are saved to flash 2 s after the last
  change.

### Reading

| Call                 | Returns                                                    |
|----------------------|------------------------------------------------------------|
| `GET info`           | API version, outputs (id, connector, group, rail), limits of every setting, network |
| `GET status`         | everything live (below); poll it every 0.5-2 s             |
| `GET config`         | the settings (passwords are never returned)                |
| `GET log`            | the last 40 events `[{"ms":…,"text":…}]`                   |
| `GET firmware`       | firmware slots, trial state, upload progress               |
| `GET problems`       | the problem log, newest 100: `{"problems":[{"boot":14,"ms":754200,"time":1797800000,"level":"warn","text":"…"}],"total","boot","kept","clockSet","lost"}`; `level` is `warn`, `error`, `fail` or `short`, `time` (Unix, UTC) only when known |
| `GET scripts`        | the expressions `[{"id","name","button","text"}]`, `max`, `nameMax`, `textMax`, `buttons`, `kept` (false: no FAT partition, lost at restart) |

`GET status`, shortened:

```json
{
  "api": 1, "uptimeS": 812,
  "health": {"level": "warn", "led": "yellow",
             "latched": [], "active": [{"level": "warn", "text": "12 V current high: 1.62 A"}]},
  "safety": {"resetReason": "power-on", "bootTrip": "", "ulpMonitor": true, "trip": "",
             "taskWatchdogMs": 5000, "heartbeatLimitMs": 1500, "rtcWatchdogMs": 10000, "tempAlert": false},
  "firmware": {"version": "PowerBoardApp 1.0.0", "trial": false,
               "primary": {"slot": "app0", "state": "confirmed"},
               "backup": {"slot": "app1", "state": "confirmed", "version": "…", "bootable": true}},
  "temperature": {"ok": true, "boardC": 41.3, "warnC": 50.0, "critC": 65.0, "shutdownC": 75.0,
                  "chipOk": true, "chipC": 52.6, "chipWarnC": 70.0, "chipCritC": 75.0},
  "ambient": {"sensor": true, "lux": 12.4, "on": true, "eyePct": 38},
  "rails": {
    "5v":  {"on": true, "good": true, "mv": 5021, "ma": 412, "avgMa": 405, "warnMa": 3000, "critMa": 3600},
    "12v": {"on": true, "good": true, "setMv": 12000, "fanSpeedPct": 100, "mv": 11980, "ma": 1620, "avgMa": 1580,
            "warnMa": 1500, "critMa": 1900},
    "36v": {"on": true, "good": true, "setV": 0, "state": "ACTIVE_DEM", "inMv": 19940, "inMa": 820,
            "inAvgMa": 790, "inW": 15.8, "warnMa": 2500, "critMa": 4000}},
  "outputs": [{"id": 1, "connector": "J501", "group": "fans", "name": "Fans 1",
               "want": true, "on": true, "fault": false}, "…"],
  "blower": {"auto": true, "dutyPct": 40, "rpm": 5200, "stalled": false, "boosting": false},
  "usbPd": {"chip": true, "vbusSwitch": true, "attached": true, "pd": true, "vbusMv": 19950,
            "contractMv": 20000, "contractMa": 3000, "contractW": 60.0, "pdo": "Fixed 20.00 V 3.00 A",
            "typeCRpMa": 3000, "polarity": "CC1", "pdRev": "3.0", "partnerPd3": true, "maxSourceW": 60.0,
            "sourceCaps": [{"type": "fixed", "minMv": 5000, "maxMv": 5000, "maxMa": 3000, "maxMw": 15000, "text": "…"}],
            "requestMv": 0, "lastRequest": {"mv": 9000, "state": "done"}},
  "eyes": {"on": true, "brightness": 40, "effect": "steady", "speed": 50, "expressionEffect": "throb",
           "colors": ["#00A0FF", "#00A0FF"], "leds": [1, 2]},
  "scripts": {"buttons": [true, false, false, false],
              "running": [{"id": 1, "name": "Snarl", "line": 6, "held": true, "by": "button 1"}],
              "lastError": "…"},
  "problems": {"count": 2, "rev": 2, "kept": true},
  "network": {"apSsid": "PowerBoard-1A2B", "apIp": "192.168.4.1", "apClients": 1, "hostname": "power-board.local",
              "staSsid": "", "staConnected": false, "otaUser": "admin",
              "ble": {"on": true, "running": true, "name": "PowerBoard-1A2B", "connected": 1, "paired": 2}}
}
```

`health.level` is `ok`, `warn`, `fail` or `short`; `latched` faults stay
until cleared, `active` ones follow the present state.
`eyes.expressionEffect` is there while an expression sets the eyes.
`scripts.buttons` are the J205 buttons (true = pressed). `GET info` also
lists `eyeEffects` and the number of `buttons`.

### Commands

| Call                    | Body                                         |
|-------------------------|----------------------------------------------|
| `POST outputs`          | `{"id":3,"on":true}` (1-8) or `{"group":"fans","on":false}` (`fans`, `motors`, `all`) |
| `POST rails`            | `{"rail":"12v","on":true}`, `{"rail":"12v","mv":11500}`, `{"rail":"36v","v":24}` (0 = resistor) |
| `POST eyes`             | `{"on":true,"brightness":40,"color":"#ff2000"}` or `{"colors":["#ff0000","#00ff00"]}`, `{"effect":"throb","speed":70}`, `{"random":"same"}` or `"each"` (any subset) |
| `POST pd`               | `{"mv":9000,"save":true}`: 5000, 9000, 12000, 15000, 20000; 0 = back to the SW101 setting. Answers 202 `{"ok":true,"pending":true}` at once; every output is off for a few seconds, then `status.usbPd.lastRequest.state` is `done` or `failed` (with `error`). |
| `POST faults/clear`     | `{}`                                         |
| `POST alloff`           | `{}`: every output and the 12 V / 36 V rails off |
| `POST estop`            | `{}`: emergency stop, held until faults are cleared |
| `POST reboot`           | `{}`                                         |
| `POST config`           | any part of the settings (below)             |
| `POST firmware`         | the `.bin`, `Content-Type: application/octet-stream`, basic auth |
| `POST firmware/confirm` | `{}`, basic auth: confirm the running firmware now |
| `POST firmware/backup`  | `{}`, basic auth: start the backup firmware  |
| `POST scripts`          | `{"id":0,"name":"Snarl","button":1,"text":"…"}`: save (id 0 = new); answers `{"ok":true,"id":3}`, or the first mistake with its line |
| `POST scripts/check`    | `{"text":"…"}`: find mistakes, save nothing |
| `POST scripts/run`      | `{"id":1,"hold":true}`: like a press; with `hold`, held until `scripts/release` |
| `POST scripts/release`  | `{"id":1}`: like letting go of the button    |
| `POST scripts/stop`     | `{"id":1}`, or `{}` for all: stop, undoing its outputs |
| `POST scripts/delete`   | `{"id":1}`                                   |
| `POST ble/forget`       | `{}`: forget every paired phone              |
| `POST problems/clear`   | `{}`: clear the problem log, flash too       |
| `POST clock`            | `{"unix":1797800000}`: the time (seconds, UTC), so problems get a date; the page sends it |

### Settings (`GET` / `POST config`)

Send only what changes. Nothing is changed if any field is wrong; the
error lists every bad field. The answer has `"wifiRestart":true` when Wi-Fi
restarts to apply it (the phone must reconnect).

```json
{
  "wifi":    {"apSsid": "PowerBoard-1A2B", "apPassword": "…", "staSsid": "", "staPassword": "…",
              "otaPassword": "…"},
  "ble":     {"on": true, "passkey": "482913"},
  "rails":   {"v12Mv": 12000, "v36V": 0, "pdRequestMv": 0},
  "limits":  {"i12WarnMa": 1500, "i12CritMa": 1900, "i5WarnMa": 3000, "i5CritMa": 3600,
              "i36WarnMa": 2500, "i36CritMa": 4000,
              "tempWarnC": 50.0, "tempCritC": 65.0, "tempShutdownC": 75.0,
              "chipWarnC": 70.0, "chipCritC": 75.0},
  "blower":  {"auto": true, "dutyPct": 60, "offC": 35.0, "startC": 40.0, "fullC": 55.0,
              "minPct": 25, "maxPct": 100, "boostWithMotors": true},
  "leds":    {"status": [0], "eyes": [1, 2], "statusBrightness": 15},
  "eyes":    {"on": true, "brightness": 40, "effect": "steady", "speed": 50,
              "colors": ["#00A0FF", "#00A0FF"]},
  "ambient": {"on": true, "statusLeds": true, "darkLux": 5, "brightLux": 200, "darkPct": 25},
  "outputs": {"names": ["Fans 1", "…"], "restoreOnBoot": false}
}
```

| Field | Range |
|---|---|
| `apSsid` | 1-32 characters; `""` = the default name |
| `apPassword`, `otaPassword` | 8-63 / 8-32 characters (write only) |
| `staSsid`, `staPassword` | `""` = don't join a network / open network |
| `ble.passkey` | 6 digits, as a string (write only); a change forgets every paired phone |
| `v12Mv` | 6000-12000 |
| `v36V` | 0 (resistor, 36 V) or 6-36 |
| `i12*Ma` | 100-1950, warning below the limit |
| `i5*Ma` | 100-3700, warning below the limit |
| `i36*Ma` | 100-6000, warning below the limit (36 V converter input) |
| `temp*C` | 30-100 °C (86-212 °F), warning < motors off ≤ everything off |
| `leds.status`, `leds.eyes` | pixel numbers 0-15, up to 4 each, no pixel in both |
| `ambient.darkLux`, `ambient.brightLux` | 1-1999 and 2-2000 lx, dark below full |
| `ambient.darkPct` | 0-100 % of the eyes' light in the dark (0 = off in the dark) |
| `restoreOnBoot` | switch the last outputs back on at power-up (not after a fault restart) |

`GET config` returns `apSsidIsDefault`, `apPasswordSet` and
`ble.passkeyIsDefault` instead of the passwords.

## Libraries

| Library | Version | From | Checked |
|---|---|---|---|
| ArduinoJson | 7.4.3 (latest) | Benoit Blanchon, MIT, Arduino library index | |
| WebServer, WiFi, ESPmDNS, ArduinoOTA, Update, Preferences, SPI, Wire, Network, FS, FFat, Hash | 4.0.0 (latest core) | arduino-esp32 (Espressif) | MOSI idle level, `WebServer` timeouts |
| BLE | 4.0.0 (latest core) | arduino-esp32, on NimBLE for the ESP32-S3 | passkey pairing, notify when the stack's buffers are full (sent again), 3 connections and 3 bonds (core settings) |
| DRV81646 | 1.0.0 | `../libraries` | frame, parity, SPI mode 1, 2 MHz limit, chain order: SLVSI23A 5.6, 6.4.3 |
| TPS55289 | 1.0.0 | `../libraries` | registers 00h-07h, STATUS bits, current limit, feedback ratios: SLVSGA9A 7.6 |
| LM51261A | 1.0.0 | `../libraries` | address 60h, OPERATION_STATE, STATUS_BYTE, CLEAR_FAULTS: SNVSCO2 7 |
| CYPD3177 | 1.0.0 | `../libraries` | address 08h, PD_STATUS, SELECT_SINK_PDO, PD_RESPONSE, "SNKP" write: same as ANAVI's example sketch. The other registers need Infineon's HPI specification, which isn't in the project. |
| FanControl | 1.0.0 | `../libraries` | |

The INA3221 (SBOS576C 7.6) and TMP102 (SBOS397I 6.5) code is in
`board.cpp`. All library examples compile without warnings.

## Files

| File | Contents |
|---|---|
| `PowerBoardApp.ino` | setup and loop |
| `config.h` | defaults and hardware limits |
| `board.*` | rails, converters, INA3221, TMP102, DRV81646 chain, PD, blower, LED chain |
| `app.*` | outputs, protection, status LED, eyes and eye effects, PD requests, JSON |
| `api.*` | the JSON API calls, for Wi-Fi and Bluetooth |
| `ble.*` | the JSON API over Bluetooth LE (own task) |
| `script_lang.*` | the expression language: parser and runner (plain C++) |
| `scripts.*` | expressions on the board: file, J205 buttons, running them |
| `test/script_test.cpp` | test of the expression language, on the computer |
| `test/light_test.cpp`, `test/run_light_test.sh` | test of the colour maths and the dimming in low light, on the computer |
| `test/problems_test.cpp`, `test/host/`, `test/run_problems_test.sh` | test of the problem log on the computer, with stand-ins for the flash and the locks |
| `screenshots/` | the page, with a simulated board |
| `safety.*`, `safety_ll.*` | watchdogs, ULP monitor, power cut |
| `problems.*` | the problem log in flash |
| `storage.*` | the FAT partition (expressions, problem log) |
| `firmware.*` | primary/backup slots, trial and rollback, upload |
| `web.*`, `page.h` | Wi-Fi, web page (also the Bluetooth copy), firmware upload, Arduino IDE network port (own task) |
| `console.*` | USB Serial/JTAG menu |
| `settings.*` | settings in flash |

## Known limits

- Nothing has been tested on hardware.
- The CYPD3177 registers beyond the four the ANAVI example also uses are
  not checked against Infineon's HPI specification.
- Only the 36 V converter's input current is measured, not the board's
  total; the 36 V output voltage and current aren't measured.
- The 36 V rail can't go below the USB-C voltage, and it never reaches
  0 V while USB-C is connected. A short on +36V draws from VBUS through
  L401 and the high-side FET's diode. The firmware reports it, but can't
  stop it: the NX20P5090 has no current limit, the CYPD3177 has no sense
  resistor here, and its sink FET disable register is BCR-PLUS only. The
  charger's own over-current protection, or unplugging, stops it.
- The ULP monitor and the watchdog interrupt only send the "all off" frame
  while +12V is up (U502 is reached through U501). The firmware never runs
  the motors without 12 V, and every start-up clears U502 again.
- The RTC watchdog time is approximate (internal RC clock).
- Bluetooth hasn't been tried with a phone yet (Chrome or Bluefy). A
  phone usually starts pairing by itself when the first request is
  refused; if one doesn't, pair it in its Bluetooth settings first.
- Over Bluetooth the page polls every 1.5 s, and a status reply is a few
  kB: expect it to feel slower than Wi-Fi. No firmware upload over
  Bluetooth.
- The fan speed is one voltage for every fan group (2-wire fans).
- Problems get a date only once a page has given the board the time since
  its start; before that, the start number and the time since the start.
- Writing flash pauses both processor cores for a few milliseconds per
  write (more when a sector is erased). The protection runs on, delayed
  by that much; the converters' and drivers' own current limits and the
  INA3221's alert lines don't wait for the software.
