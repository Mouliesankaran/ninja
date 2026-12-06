#pragma once
#include <Arduino.h>

void webCommInit();       // mounts LittleFS, sets up routes + WebSocket, starts server
void webCommUpdate();     // call every loop() - periodic diagnostics broadcast + client cleanup
