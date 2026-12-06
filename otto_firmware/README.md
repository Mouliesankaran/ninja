# Otto Firmware V4.0 - File Placement & Setup

## V4.0 changelog (this update)

**Walk Mode gait replaced with your proven OttoNinjaHumanoid reference logic.**
The previous sine-wave gait was a guess. This version ports the actual
algorithm from `NinjaWalkForward/Backward/Left/Right` in your reference
project: tilt both legs to shift weight onto one side (~300ms), briefly spin
the now-unweighted foot/wheel forward as a "step", short pause, tilt weight
to the other side, step with the other foot, repeat. Turning works exactly
like the reference does it too: one side's step gets shortened
(50ms vs 300ms), which pivots the robot instead of walking straight. Ported
to be non-blocking (millis() state machine) instead of the reference's
delay()-based version, so WiFi/OLED/WebSocket keep running smoothly during
walking.

**Home Position + Reset buttons added**, both under Operating Mode:
- **Home**: legs go to the calibrated standing pose (`HOME_LEFT_LEG_ANGLE` =
  139, `HOME_RIGHT_LEG_ANGLE` = 40, in `config.h`), everything else to 90.
  This is also now the robot's resting pose whenever movement stops or the
  mode changes - not flat 90, which isn't this robot's real standing
  position.
- **Reset**: hard override, every servo to flat 90 (unchanged from before).

**Wheel Mode confirmed wheel-only.** Only `leftWheel`/`rightWheel` move in
Wheel Mode (already correct); legs now park at the calibrated HOME angles
instead of flat 90 while wheels drive, like a proper 2-wheel RC car with its
legs tucked in a stable resting pose.

**Wheel stop-trim added.** `WHEEL_LEFT_STOP_TRIM` / `WHEEL_RIGHT_STOP_TRIM`
in `config.h` (default 0). If a wheel creeps while "stopped", nudge its trim
a few degrees - cheap continuous-rotation servos rarely stop dead-center at
exactly 90.

**Dance Mode is now one-shot.** Pressing the Dance tile plays exactly one
sequence and auto-stops - no more dancing forever. The button is a trigger
now (always starts a fresh run), not a toggle.

**Mode-switch servo writes staggered** (~15ms apart instead of instant) to
soften the current-draw spike at the exact moment you saw WiFi disconnects.
This is a minor firmware-side mitigation only - see the power section below
for the actual fix.

### Power / WiFi instability - hardware fix (dot-board-friendly)

You're running everything from a single 5V/2A charger with no room for
per-servo capacitors. With only 1-2 capacitors available, do this:

1. **One bulk electrolytic capacitor, 2200uF, 16V minimum**, across the
   servo 5V rail and GND, placed as close as possible to the point on your
   perfboard where all 7 servo V+ wires actually converge (not out at an
   individual servo - at the common rail node, so it can smooth the combined
   spike from all servos, not just one).
2. **One small ceramic capacitor, 100nF-1uF**, right at the ESP32-S3's own
   3.3V/5V input pin, for high-frequency logic-side noise decoupling.
3. Keep servo ground and ESP32 ground on the same copper trace/rail with as
   short a path as possible between them - a long, thin ground return path
   adds resistance that a capacitor can't fix.
4. If it's still unstable after this, a 5V/2A source is genuinely marginal
   for 7 servos - a 5V/3A+ supply would remove the problem at the root, but
   the capacitor above should meaningfully help in the meantime.

## V3.3 changelog

Your Serial log finally exposed the real bug:
```
ledcSetup(): No more LEDC channels available! (maximum 8) or bit width too big (maximum 14)
```

`motion.cpp` was configuring every servo's LEDC channel with **16-bit** PWM
resolution, but this core/chip combination only supports up to **14-bit**.
`ledcSetup()` was silently failing on *every single servo, every single
call* - and the old code never checked its return value, so it kept
printing "-> centered" and moving on regardless. That's the actual reason
no servo has ever reliably responded, through this entire debugging
session - all the wiring/library/channel-numbering fixes before this were
real and worth keeping, but this resolution bug was sitting underneath all
of them the whole time.

**Fix:**
- `SERVO_PWM_RES_BITS` dropped from 16 to **12** (4096 steps per 20ms cycle -
  far more precision than a physical servo can even use, safely under the
  14-bit ceiling).
- `ledcSetup()`'s return value is now checked. A failure logs
  `[SERVO] ERROR: ledcSetup FAILED for <name> (channel N)` and leaves that
  channel un-attached instead of silently pretending it worked.
- Boot log now prints `-> NOT READY` instead of `-> centered` for any servo
  whose channel didn't actually initialize, so this class of bug can never
  hide silently again.

This error was also firing continuously on every single servo command
(every walk-gait tick, every slider move) - which is the most likely
explanation for the garbled/static OLED pattern in your photo: repeated
failed low-level driver calls + the resulting electrical/timing noise very
plausibly corrupted the I2C framebuffer transfer. Worth confirming the OLED
looks clean now that this error storm is gone.

## V3.2 changelog

**OLED wasn't a wiring/code-logic problem - it was the wrong driver library.**
You ran 3 isolated test sketches:
- `Adafruit_SSD1306` library -> worked ("HELLO" displayed, found device at 0x3C)
- `U8g2` (SH1106 driver) -> worked ("HELLO" displayed)
- `Adafruit_SH110X` (what this project was using) -> failed

Since the plain `Adafruit_SSD1306` library successfully drove your panel, your
physical OLED chip is an **SSD1306**, not an SH1106. `oled_faces.cpp` was
built against `Adafruit_SH110X`/`Adafruit_SH1106G`, which is the wrong driver
for this exact hardware - hence "OLED not found" style failures.

**Fix:** `oled_faces.cpp` now uses `Adafruit_SSD1306` (`display.begin(
SSD1306_SWITCHCAPVCC, OLED_I2C_ADDR)` instead of SH110X's `display.begin(addr,
reset)`), and every `SH110X_WHITE`/`SH110X_BLACK` color constant is now
`SSD1306_WHITE`/`SSD1306_BLACK`. `platformio.ini`'s `lib_deps` swapped
accordingly. No pin changes needed - `OLED_SDA_PIN`/`OLED_SCL_PIN` in
`config.h` (8/9) were already correct, confirmed by your own working test
sketches.

## V3.1 changelog

You provided your working ESP8266 reference project (`OttoNinja_APP_OLED.ino`)
and reported that after the V3.0 fix, **zero** servos moved (down from 2
working before) and WiFi kept connecting/disconnecting.

**What the reference project showed:** it never holds all 7 servos attached
at once. It does `attach() -> write() -> detach()` around each move, only
keeping a servo's PWM channel "live" while it's actually being positioned.

**Applied here:** `motion.cpp`'s servo driver now does the same thing, adapted
to be non-blocking for our WebSocket/event-driven architecture. Each servo
auto-attaches on its first command and auto-detaches `SERVO_IDLE_DETACH_MS`
(400ms) after its *last* command - so a servo you're not actively moving
goes electrically quiet, while a servo mid-gait (walking, dancing, driving)
gets refreshed every loop and never times out. This still uses one fixed,
explicit LEDC channel per servo (0-6) from the V3.0 fix - that part was
already correct - it's the *lifecycle* around attach/detach that's new.

Net effect: far fewer PWM channels are ever simultaneously active, which
directly reduces both idle current draw and interrupt/timer load competing
with the WiFi radio - the most likely contributor to both bugs at once.

**WiFi stability fix:** `WiFi.setSleep(false)` is now set after `softAP()`.
ESP32 WiFi power-save (modem sleep) defaults to ON, and in AP mode this is a
well-documented cause of exactly "continuously connects and disconnects" -
the radio dozes between beacons and connected clients time out. Also pinned
the AP to a fixed channel (6) instead of auto-negotiating one.

**Added: buzzer feedback (GPIO 12).** New `buzzer.h`/`buzzer.cpp` module,
fully non-blocking (millis()-based, never calls `delay()`). Beeps on:
- Wheel Mode <-> Walk Mode switch (single beep)
- Dance Mode on/off (double-beep on, single beep off)
- Obstacle Avoidance on/off (double-beep on, single beep off) + a short
  chirp every time an obstacle is actually detected
- A phone/browser connecting over WebSocket (short chirp)
- Boot complete / ready to connect (triple chirp)

If you'd rather use a passive piezo with a tone instead of a click, swap the
`digitalWrite(PIN_BUZZER, HIGH/LOW)` calls in `buzzer.cpp` for
`tone(PIN_BUZZER, 2000)` / `noTone(PIN_BUZZER)`.

## V3.0 changelog

**Root cause found for the servo bugs.** `platformio.ini` pins
`platform = espressif32@6.3.2`, which locks the Arduino-ESP32 core at
**v2.0.9** - the *legacy* LEDC PWM API. The `ESP32Servo` library pulled from
the registry (v3.x) targets the *newer* core's simplified LEDC API, and its
internal channel bookkeeping does not work correctly against the old core:
channels silently collided after the first couple of `attach()` calls. That
single mismatch explains everything you were seeing:

- only `head`/`leftHand` responded (they happened to land on valid channels)
- moving one servo sometimes moved a different one (two servos sharing one
  physical LEDC channel)
- Wheel/Walk mode "not switching in real time" (same cause - the leg/wheel
  servos were exactly the broken channels)

**Fix:** `motion.cpp` no longer uses ESP32Servo at all. It drives the LEDC
peripheral directly with `ledcSetup`/`ledcAttachPin`/`ledcWrite`, giving each
of the 7 servos its own fixed, explicit channel (0-6). No auto-search, no
shared library state, no possibility of collision. `ESP32Servo` has been
removed from `lib_deps`.

**Added: OTA firmware updates.** A "Firmware" (OTA) tab in the web UI lets
you upload a compiled `.bin` straight from the browser over WiFi - no cable,
no PlatformIO CLI needed for routine updates. See section 4 below.

## 1. Where every file goes (PlatformIO project root)

```
your-project/
├── platformio.ini          <- replace/merge with the one provided
├── include/
│   ├── config.h              <- updated (PIN_BUZZER added)
│   ├── motion.h
│   ├── oled_faces.h
│   ├── ultrasonic.h
│   ├── sequences.h
│   ├── ota.h
│   ├── buzzer.h              <- NEW
│   └── web_comm.h
├── src/
│   ├── main.cpp             <- updated (buzzer wiring)
│   ├── motion.cpp            <- REWRITTEN (attach/detach lifecycle)
│   ├── oled_faces.cpp
│   ├── ultrasonic.cpp        <- updated (buzzer hooks)
│   ├── ota.cpp
│   ├── buzzer.cpp            <- NEW
│   └── web_comm.cpp          <- updated (WiFi stability fix)
└── data/                     <- NEW folder, sits next to src/ and include/
    ├── index.html
    ├── style.css
    └── app.js
```

`data/` is a special PlatformIO folder: its contents get flashed into a LittleFS
partition on the chip and served by the web server, instead of being baked into
the firmware as one giant `PROGMEM` string like the old version. This is why
HTML/CSS/JS are now separate files.

## 2. One-time extra step: upload the filesystem

Besides the normal "Upload" (firmware), you must **also** run the filesystem
upload once (and again whenever you edit `data/`):

- PlatformIO IDE (VS Code): sidebar -> Project Tasks -> your env -> Platform ->
  **Upload Filesystem Image**
- CLI: `pio run --target uploadfs`

If you forget this step, the ESP32 will boot fine but the web page will 404
("LittleFS mount failed" in the Serial log).

## 3. Wiring (current pin map)

| Function              | Pin |
|------------------------|-----|
| Head servo              | GPIO 1  |
| Left hand servo         | GPIO 2  |
| Right hand servo        | GPIO 3  |
| Left leg (hip) servo    | GPIO 4  |
| Right leg (hip) servo   | GPIO 5  |
| Left wheel (ankle) servo| GPIO 6  |
| Right wheel (ankle) servo| GPIO 7 |
| OLED SDA                | GPIO 8  |
| OLED SCL                | GPIO 9  |
| HC-SR04 TRIG             | GPIO 10 |
| HC-SR04 ECHO             | GPIO 11 |
| Buzzer                   | GPIO 12 |

Power the HC-SR04 from 5V (it needs it for reliable ranging) and make sure ECHO
is either 5V-tolerant on your board or run through a voltage divider - ESP32-S3
GPIOs are not 5V tolerant.

**Servo power:** if WiFi still drops specifically when several servos move at
once, add a 470-1000uF electrolytic capacitor across the servo power rail
(close to the servos) and make sure servos are on their own 5-6V supply with
a common ground back to the ESP32-S3 - not powered from the board's onboard
regulator. Current spikes from servo movement are a very common cause of
brownout-style resets/WiFi hiccups on small boards like this one.

## 4. What changed functionally

- **Ultrasonic obstacle avoidance** - toggle from the "Smart Features" card in
  the UI. Non-blocking state machine: drive forward -> stop -> reverse ->
  turn (alternating side) -> repeat. Works in both Wheel and Walk mode because
  it drives through the same `motionMove()` function the D-pad uses.
- **Dance Mode** - toggle from the "Dance" tile. Auto-chains through a small
  library of servo sequences (groove / arm swing / hip wiggle) indefinitely
  until turned off, instead of playing one fixed pose.
- **Animated OLED faces** - every expression is now a function of elapsed
  time (breathing eyes, roaming pupils, floating "z"s, a falling tear,
  heartbeat pulse, etc.) instead of a single static bitmap, plus a random
  idle auto-blink layered on top so the face never looks frozen. Added
  `angry`, `surprised`, and `love` on top of your original set.
- **Wheel Mode / Walk Mode** - `setRobotMode()` switches how directional
  commands are interpreted:
  - **Wheel Mode**: `leftWheel`/`rightWheel` servos run as continuous-rotation
    drive wheels.
  - **Walk Mode**: `leftLeg`/`rightLeg` (hips) + `leftWheel`/`rightWheel`
    (ankles) run a sinusoidal Otto-style walking gait, matching how the
    original `SEQ_WALK_POSE` already paired those four servos.
- **New web UI** - dark theme with a red accent, a circular drag-to-steer
  D-pad, quick-action tiles, and a bottom tab bar (Control / Servos / Face /
  Diagnostics), styled after the mood of your reference screenshot without
  copying its branding/logo.

## 5. WebSocket protocol (unchanged messages + new ones)

Client -> Server:
```json
{"type":"servo",  "id":"head", "angle":120}
{"type":"preset", "name":"wave"}
{"type":"oled",   "expr":"happy"}
{"type":"mode",   "value":"walk"}              // "wheel" | "walk"
{"type":"move",   "dir":"forward"}             // "forward"|"backward"|"left"|"right"|"stop"
{"type":"toggle", "feature":"obstacleAvoid", "state":true}
{"type":"toggle", "feature":"dance", "state":true}
```

Server -> Client (broadcast every 1s + on connect/change):
```json
{"type":"status","heap":..,"rssi":..,"ip":"..","uptime":..,"servosOk":7,
 "mode":"wheel","obstacleAvoid":false,"distanceCm":34,"danceMode":false,
 "expression":"happy"}
{"type":"servoUpdate","id":"head","angle":120}
```

## 6. Tuning notes

- `motion.cpp` -> `driveWheels()`: flip the sign on a wheel's line if it spins
  backwards for your servo/mounting orientation.
- `motion.cpp` -> `walkGaitUpdate()`: `hipAmp`/`ankleAmp`/`periodMs` control
  stride size and walking speed - tune to your leg geometry.
- `ultrasonic.cpp`: `OBSTACLE_THRESHOLD_CM` (default 20cm), `REVERSE_MS`,
  `TURN_MS` control how the avoidance behavior feels.

## 7. Using OTA updates

1. Build normally in PlatformIO (don't upload) - this produces
   `.pio/build/<env>/firmware.bin`.
2. Connect your PC/phone to the robot's own WiFi AP (`Jarvis_Test` /
   `12345678`), open `192.168.4.1` in a browser.
3. Go to the **OTA** tab, choose that `firmware.bin`, tap **Upload
   Firmware**. Progress bar shows upload %; the robot reboots into the new
   firmware automatically once the write verifies.

This only flashes the app partition (not `data/`) - if you also changed
`data/`, you still need one wired `pio run --target uploadfs` for that,
same as before. Every future *code* update, though, can go out purely over
WiFi from here on.
