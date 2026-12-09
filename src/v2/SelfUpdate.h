#pragma once

// A module updating its own firmware when the master offers it
// (sf::BusCommand::UpdateFirmware, see lib/sfcore/src/FirmwareUpdate.h): it
// waits until its motor stands still, joins the master's update WiFi,
// downloads the master's firmware, flashes it and restarts. While it
// downloads and flashes, its loop() is busy, so it doesn't answer on the bus.

#include <stdint.h>

#include "Console.h"
#include "Protocol.h"

namespace selfupdate {

void start(const sf::UpdateOffer& offer, sf::Out& log);

// Call from loop().
void update(sf::Out& log);

// Between the offer and the end of the update: the module takes no flaps.
bool active();

// For the status reply: sf::kFlagUpdating, sf::kFlagUpdateNoWifi, sf::kFlagUpdateFailed.
uint8_t flags();

}  // namespace selfupdate
