#pragma once

// The master's WiFi (set up with WiFiManager), network name (mDNS) and time (NTP).
//
// Without saved WiFi credentials, or if the WiFi can't be reached, the master
// opens a setup network "SplitFlap-XXXX": join it with a phone, pick the WiFi
// and enter its password. While that portal is open, port 80 belongs to it.

#include <stdint.h>
#include <time.h>

#include <string>

#include "Console.h"

namespace network {

// Starts connecting with the saved credentials (waits up to 20 s), or opens
// the setup portal.
void begin(const std::string& hostname, sf::Out& log);

// Call from loop().
void update(sf::Out& log);

bool connected();
bool portalActive();
std::string portalName();
std::string ssid();
std::string ip();
int rssi();
std::string hostname();

// Changes the mDNS name now; the DHCP name follows at the next connect.
void setHostname(const std::string& hostname);

// Erases the saved WiFi credentials. Restart afterwards.
void forgetWifi();

// Time zone (POSIX TZ string) and NTP server. Can be called again any time.
void configureTime(const std::string& timezone, const std::string& ntpServer);

// The local time, or false while it isn't known yet.
bool localTime(struct tm& out);

}  // namespace network
