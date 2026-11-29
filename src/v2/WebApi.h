#pragma once

// The master's web page and REST API (README, "REST API").

#include "Console.h"

namespace web {

// The console that POST /api/console runs commands on.
void setConsole(sf::Console* console);

void begin();   // starts the server on port 80
void stop();    // frees port 80 for the WiFi setup portal
void update();  // call from loop() while running

}  // namespace web
