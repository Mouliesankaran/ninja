#pragma once
#include <ESPAsyncWebServer.h>

// Registers the browser-based OTA firmware update endpoint (POST /update)
// on the given server instance. Call once from webCommInit(), before
// server->begin().
void otaInit(AsyncWebServer* server);

// True while an OTA upload is actively being written to flash.
bool otaInProgress();
