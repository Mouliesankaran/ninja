#include "web_comm.h"
#include "config.h"
#include "motion.h"
#include "ultrasonic.h"
#include "oled_faces.h"
#include "ota.h"
#include "buzzer.h"

#include <WiFi.h>
#include <LittleFS.h>
#include <ESPAsyncWebServer.h>
#include <AsyncTCP.h>
#include <ArduinoJson.h>

const char* AP_SSID     = "Jarvis_Test";
const char* AP_PASSWORD = "12345678";
static IPAddress AP_LOCAL_IP(192, 168, 4, 1);
static IPAddress AP_GATEWAY(192, 168, 4, 1);
static IPAddress AP_SUBNET(255, 255, 255, 0);

static AsyncWebServer server(80);
static AsyncWebSocket ws("/ws");

static unsigned long bootMillis = 0;
static unsigned long lastDiagBroadcast = 0;
static const unsigned long DIAG_INTERVAL_MS = 1000;

// ============================================================================
// OUTBOUND MESSAGES
// ============================================================================

static void broadcastServoUpdate(uint8_t index) {
  StaticJsonDocument<128> doc;
  doc["type"]  = "servoUpdate";
  doc["id"]    = servoNames[index];
  doc["angle"] = motionGetAngle(index);
  String payload;
  serializeJson(doc, payload);
  ws.textAll(payload);
}

static void broadcastDiagnostics() {
  StaticJsonDocument<384> doc;
  doc["type"]         = "status";
  doc["heap"]         = ESP.getFreeHeap();
  doc["rssi"]         = WiFi.softAPgetStationNum() > 0 ? WiFi.RSSI() : 0;
  doc["ip"]           = WiFi.softAPIP().toString();
  doc["uptime"]       = millis() - bootMillis;
  doc["servosOk"]     = motionCountServosOk();
  doc["mode"]         = robotModeName(getRobotMode());
  doc["obstacleAvoid"]= obstacleAvoidIsActive();
  doc["distanceCm"]   = obstacleAvoidGetLastDistanceCm();
  doc["danceMode"]    = danceModeIsActive();
  doc["expression"]   = facesGetCurrent();

  String payload;
  serializeJson(doc, payload);
  ws.textAll(payload);
}

// ============================================================================
// INBOUND MESSAGE HANDLING
// ============================================================================

static MoveDirection dirFromString(const String& s) {
  if (s == "forward")  return MOVE_FORWARD;
  if (s == "backward") return MOVE_BACKWARD;
  if (s == "left")     return MOVE_LEFT;
  if (s == "right")    return MOVE_RIGHT;
  return MOVE_STOP;
}

static void handleWsMessage(AwsFrameInfo* info, uint8_t* data, size_t len) {
  if (!(info->final && info->index == 0 && info->len == len && info->opcode == WS_TEXT)) return;

  StaticJsonDocument<256> doc;
  if (deserializeJson(doc, data, len)) return;

  const char* type = doc["type"] | "";

  if (strcmp(type, "servo") == 0) {
    int idx = servoIndexFromName(doc["id"] | "");
    if (idx >= 0) setServoAngle(idx, doc["angle"] | SERVO_CENTER_ANGLE);
  }
  else if (strcmp(type, "preset") == 0) {
    runPreset(doc["name"] | "");
  }
  else if (strcmp(type, "oled") == 0) {
    facesSetExpression(doc["expr"] | "");
  }
  else if (strcmp(type, "mode") == 0) {
    String value = doc["value"] | "wheel";
    setRobotMode(value == "walk" ? MODE_WALK : MODE_WHEEL);
  }
  else if (strcmp(type, "move") == 0) {
    motionMove(dirFromString(doc["dir"] | "stop"));
  }
  else if (strcmp(type, "toggle") == 0) {
    String feature = doc["feature"] | "";
    bool state = doc["state"] | false;
    if (feature == "obstacleAvoid") obstacleAvoidSet(state);
    else if (feature == "dance")    danceModeSet(state);
  }
}

static void onWsEvent(AsyncWebSocket* server, AsyncWebSocketClient* client,
                       AwsEventType type, void* arg, uint8_t* data, size_t len) {
  switch (type) {
    case WS_EVT_CONNECT:
      Serial.printf("[WS] Client #%u connected from %s\n", client->id(), client->remoteIP().toString().c_str());
      buzzerBeep(60);
      broadcastDiagnostics();
      for (int i = 0; i < SV_COUNT; i++) broadcastServoUpdate(i);
      break;
    case WS_EVT_DISCONNECT:
      Serial.printf("[WS] Client #%u disconnected\n", client->id());
      break;
    case WS_EVT_DATA:
      handleWsMessage((AwsFrameInfo*)arg, data, len);
      break;
    default: break;
  }
}

// ============================================================================
// SETUP
// ============================================================================

void webCommInit() {
  bootMillis = millis();
  motionSetServoUpdateCallback(broadcastServoUpdate);

  if (!LittleFS.begin(true)) {
    Serial.println("[FS] LittleFS mount failed - did you run 'Upload Filesystem Image'?");
  }

  WiFi.mode(WIFI_AP);
  WiFi.softAPConfig(AP_LOCAL_IP, AP_GATEWAY, AP_SUBNET);

  // channel=6 (fixed, avoids auto-channel renegotiation hiccups), no hidden
  // SSID, max_connection=4. The critical line is WiFi.setSleep(false):
  // ESP32 WiFi power-save (modem sleep) is ON by default, and in AP mode it
  // is a well-known cause of exactly this "continuously connects and
  // disconnects" symptom - the radio dozes between beacons and clients time
  // out waiting for it. Disabling sleep keeps the radio fully awake.
  WiFi.softAP(AP_SSID, AP_PASSWORD, /*channel=*/6, /*hidden=*/0, /*max_connection=*/4);
  WiFi.setSleep(false);

  Serial.print("[WIFI] AP IP: ");
  Serial.println(WiFi.softAPIP());
  Serial.printf("[WIFI] SSID: %s   Password: %s\n", AP_SSID, AP_PASSWORD);

  // Serve the UI straight from LittleFS (data/index.html, style.css, app.js)
  server.serveStatic("/", LittleFS, "/").setDefaultFile("index.html");

  server.onNotFound([](AsyncWebServerRequest* request) {
    request->send(404, "text/plain", "Not Found");
  });

  ws.onEvent(onWsEvent);
  server.addHandler(&ws);

  otaInit(&server);

  server.begin();
  Serial.println("[WEB] Server started");
}

void webCommUpdate() {
  unsigned long now = millis();
  if (now - lastDiagBroadcast >= DIAG_INTERVAL_MS) {
    lastDiagBroadcast = now;
    broadcastDiagnostics();
  }
  ws.cleanupClients();
}
