# How to Run Otto Firmware

This guide covers building, flashing, wiring, and operating the **Otto Firmware** project on an **ESP32-S3 Super Mini** (`esp32-s3-zero` PlatformIO environment).

> [!CAUTION]
> **Pre-build check:** In [`src/main.cpp`](src/main.cpp#L18), line 18 is currently missing a trailing semicolon (`;`):
> ```cpp
> Serial.println("\n=== Otto Firmware V3.1 - Booting ===")
> ```
> Add `;` at the end of that line before compiling, otherwise the build will fail.

---

## 1. Prerequisites

- **VS Code** with the **PlatformIO IDE** extension (or **PlatformIO Core CLI** `pio`).
- **USB data cable** connected to the ESP32-S3 Super Mini.
- **Libraries** (automatically installed by PlatformIO from `platformio.ini`):
  - `ESP32Async/ESPAsyncWebServer`
  - `ESP32Async/AsyncTCP`
  - `adafruit/Adafruit GFX Library`
  - `adafruit/Adafruit SSD1306`
  - `adafruit/Adafruit SH110X`
  - `bblanchon/ArduinoJson`

---

## 2. Hardware Wiring & Power

Pin definitions are in [`include/config.h`](include/config.h):

| Component | Function | GPIO Pin |
|---|---|---|
| Servo 0 | Head | `GPIO 1` |
| Servo 1 | Left Hand | `GPIO 2` |
| Servo 2 | Right Hand | `GPIO 3` |
| Servo 3 | Left Leg (hip) | `GPIO 4` |
| Servo 4 | Right Leg (hip) | `GPIO 5` |
| Servo 5 | Left Wheel (ankle / foot) | `GPIO 6` |
| Servo 6 | Right Wheel (ankle / foot) | `GPIO 7` |
| OLED (SSD1306 128×64, `0x3C`) | I2C SDA | `GPIO 8` |
| OLED (SSD1306 128×64, `0x3C`) | I2C SCL | `GPIO 9` |
| Ultrasonic (HC-SR04) | `TRIG` | `GPIO 10` |
| Ultrasonic (HC-SR04) | `ECHO` | `GPIO 11` |
| Buzzer | Active/Passive Buzzer | `GPIO 12` |

### Important Hardware Notes
- **HC-SR04 Level Shifting:** Power the HC-SR04 from 5V, and run `ECHO` (`GPIO 11`) through a voltage divider—ESP32-S3 GPIOs are **not** 5V tolerant.
- **Servo Power & Wi-Fi Stability:** Power the 7 servos from an external 5–6V supply (3A+ recommended) sharing a **common ground** with the ESP32-S3. Adding a **2200 µF (16V+)** electrolytic capacitor across the servo 5V rail and GND (where servo power wires converge) and a **100 nF–1 µF** ceramic capacitor near the ESP32-S3 power pin prevents brownouts and Wi-Fi disconnects.

---

## 3. Configure the COM Port

Check [`platformio.ini`](platformio.ini):

```ini
monitor_speed = 115200
upload_speed  = 115200
upload_port   = COM3
```

If your ESP32-S3 appears on a different port in Windows **Device Manager** (under *Ports (COM & LPT)*), update `upload_port = COM3` in `platformio.ini` to match your port (or remove the line to let PlatformIO auto-detect).

> [!TIP]
> If the ESP32-S3 does not enter flashing mode automatically, hold the **BOOT** button, press and release **RESET**, then release **BOOT** before starting the upload.

---

## 4. Build and Flash (First-Time Setup)

Because the web interface (`data/index.html`, `data/style.css`, `data/app.js`) is stored in **LittleFS** rather than embedded in firmware, you must flash **both** the firmware and the filesystem image.

### Option A: Using VS Code (PlatformIO IDE)
1. Open the `otto_firmware` folder in VS Code.
2. In the PlatformIO sidebar, expand **`esp32-s3-zero` → General** and click **Upload** to build and flash the firmware.
3. Expand **`esp32-s3-zero` → Platform** and click **Upload Filesystem Image** to flash the `data/` folder to LittleFS.
4. *(Optional)* Click **Monitor** under **General** to open the Serial Monitor at `115200` baud.

### Option B: Using PlatformIO CLI
Run from the `otto_firmware` project root:

```powershell
# 1. Build and upload the firmware
pio run --target upload

# 2. Upload the LittleFS web UI filesystem (required once, and whenever data/ changes)
pio run --target uploadfs

# 3. (Optional) Open Serial Monitor
pio device monitor
```

### Expected Boot Output
On a successful boot, the buzzer emits a **triple chirp** and the Serial Monitor (`115200` baud) prints:
- `[OLED] Initialized OK`
- `[SERVO] ... -> home (... deg)` for all 7 servos
- `[ULTRASONIC] HC-SR04 ready`
- `[WIFI] AP IP: 192.168.4.1`
- `=== Setup complete. Connect to WiFi and open 192.168.4.1 ===`

If you see `[FS] LittleFS mount failed - did you run 'Upload Filesystem Image'?` or `404` in the browser, run step 2 (`Upload Filesystem Image` / `pio run --target uploadfs`).

---

## 5. Connect & Control the Robot

1. On your phone or PC, connect to the robot's Wi-Fi Access Point (configured in [`src/web_comm.cpp`](src/web_comm.cpp)):
   - **SSID:** `Jarvis_Test`
   - **Password:** `12345678`
2. Open a browser and navigate to:
   ```
   http://192.168.4.1
   ```
3. You should hear a short buzzer chirp when the WebSocket connects, and the status pill at the top will turn green (**Connected**).

### Web UI Overview
- **Control (Main View):**
  - **Circular D-pad:** Drag or press Up/Down/Left/Right to drive (Wheel Mode) or walk (Walk Mode); release to stop.
  - **Quick Action Tiles:** `Left Hand`, `Right Hand`, `Dance` (plays one sequence and auto-stops), `Face` (jumps to OLED expressions).
  - **Operating Mode:** Switch between `Wheel Mode` (default on boot) and `Walk Mode`, or press `Home Position` (calibrated resting pose) / `Reset` (all servos to `90°`).
  - **Smart Features:** Toggle `Obstacle Avoidance` (uses HC-SR04; reverses and turns when an object is closer than 20 cm) and view live distance readings.
- **Servos Tab:** Individual `0°–180°` sliders for all 7 servos plus `Center All`.
- **Face Tab:** Switch animated OLED expressions (`happy`, `sad`, `angry`, `thinking`, `sleep`, `surprised`, `love`, `blink`, `batteryLow`, `charging`, `clear`).
- **Diagnostics Tab:** Live Free Heap, Wi-Fi RSSI, IP, Uptime, Servo Status (`7/7 OK`), Mode, Obstacle Avoid, and Dance Mode states.
- **OTA Tab:** Upload compiled `.bin` firmware updates over Wi-Fi.

---

## 6. Over-The-Air (OTA) Firmware Updates

Once the initial USB flash is done, code-only updates can be flashed over Wi-Fi:

1. Build the project without uploading (`pio run` or PlatformIO **General → Build**).
2. Locate the compiled binary at:
   `.pio/build/esp32-s3-zero/firmware.bin`
3. Connect to `Jarvis_Test` Wi-Fi and open `http://192.168.4.1`.
4. Open the **OTA** tab, choose `firmware.bin`, and click **Upload Firmware**. The robot will reboot automatically once the update completes.

> [!NOTE]
> OTA updates only flash the application firmware. If you modify files inside `data/` (`index.html`, `style.css`, `app.js`), you must re-run **Upload Filesystem Image** (`pio run --target uploadfs`) over USB.

---

## 7. Calibration & Tuning

If the robot leans while standing/walking or a wheel creeps while stopped, adjust these constants in [`include/config.h`](include/config.h) and re-flash:

- **Standing / Home Leg Angles:** `HOME_LEFT_LEG_ANGLE` (currently `37`) and `HOME_RIGHT_LEG_ANGLE` (currently `134`).
- **Wheel Stop Trim:** `WHEEL_LEFT_STOP_TRIM` and `WHEEL_RIGHT_STOP_TRIM` (default `0`; nudge by a few degrees if a continuous-rotation wheel creeps when stopped).
