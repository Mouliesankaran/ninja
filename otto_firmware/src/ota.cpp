#include "ota.h"
#include <Update.h>

// ============================================================================
// BROWSER-BASED OTA FIRMWARE UPDATE
// ----------------------------------------------------------------------------
// POST a compiled firmware.bin (PlatformIO: .pio/build/<env>/firmware.bin)
// to /update as multipart/form-data. The chip writes it straight to the
// inactive flash region via the standard ESP32 Update library and reboots
// into it automatically once the write verifies - no cable, no PlatformIO
// CLI, just the web UI's "Firmware" tab.
// ============================================================================

static bool uploadInProgress = false;

void otaInit(AsyncWebServer* server) {
  server->on(
    "/update", HTTP_POST,
    [](AsyncWebServerRequest* request) {
      bool ok = !Update.hasError();
      AsyncWebServerResponse* response =
        request->beginResponse(200, "text/plain", ok ? "OK" : "FAIL");
      response->addHeader("Connection", "close");
      request->send(response);
      uploadInProgress = false;
      if (ok) {
        Serial.println("[OTA] Update successful, rebooting...");
        delay(500);
        ESP.restart();
      } else {
        Serial.println("[OTA] Update failed");
      }
    },
    [](AsyncWebServerRequest* request, String filename, size_t index,
       uint8_t* data, size_t len, bool final) {
      if (!index) {
        uploadInProgress = true;
        Serial.printf("[OTA] Update starting: %s\n", filename.c_str());
        if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
          Update.printError(Serial);
        }
      }
      if (len && Update.write(data, len) != len) {
        Update.printError(Serial);
      }
      if (final) {
        if (Update.end(true)) {
          Serial.printf("[OTA] Update complete: %u bytes\n", (unsigned)(index + len));
        } else {
          Update.printError(Serial);
        }
      }
    }
  );
}

bool otaInProgress() { return uploadInProgress; }
