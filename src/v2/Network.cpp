#include "Network.h"

#include <ESP8266WiFi.h>
#include <ESP8266mDNS.h>
#include <WiFiManager.h>

namespace network {

namespace {

WiFiManager gWifiManager;
std::string gHostname;
std::string gPortalName;
bool gWasConnected = false;
bool gMdnsStarted = false;
bool gTimeReported = false;
uint32_t gDisconnectedSince = 0;

// Reopen the setup portal if the WiFi stays away this long.
constexpr uint32_t kReopenPortalMs = 5u * 60u * 1000u;

void startMdns(sf::Out& log) {
  if (gMdnsStarted) MDNS.end();
  gMdnsStarted = MDNS.begin(gHostname.c_str());
  if (gMdnsStarted) {
    MDNS.addService("http", "tcp", 80);
    log.printf("Network: http://%s.local/\n", gHostname.c_str());
  } else {
    log.println("Network: mDNS didn't start");
  }
}

}  // namespace

void begin(const std::string& hostname, sf::Out& log) {
  gHostname = hostname;
  char name[24];
  snprintf(name, sizeof(name), "SplitFlap-%04X", static_cast<unsigned>(ESP.getChipId() & 0xFFFF));
  gPortalName = name;

  WiFi.persistent(true);
  gWifiManager.setDebugOutput(false);
  gWifiManager.setConfigPortalBlocking(false);
  gWifiManager.setConnectTimeout(20);
  gWifiManager.setHostname(hostname.c_str());
  gWifiManager.setTitle("SplitFlap");
  static const char* menu[] = {"wifi", "info", "exit"};
  gWifiManager.setMenu(menu, 3);
  gWifiManager.setAPCallback([](WiFiManager*) {});

  log.println("Network: connecting to the WiFi...");
  if (gWifiManager.autoConnect(gPortalName.c_str())) {
    log.printf("Network: connected to %s, IP %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
  } else {
    log.printf("Network: no WiFi. Join the network \"%s\" with a phone to set it up.\n", gPortalName.c_str());
  }
}

void update(sf::Out& log) {
  gWifiManager.process();

  const bool isConnected = WiFi.status() == WL_CONNECTED;
  if (isConnected && gWifiManager.getConfigPortalActive()) {
    gWifiManager.stopConfigPortal();  // the WiFi came back on its own
  }

  if (isConnected && !gWasConnected) {
    log.printf("Network: connected to %s, IP %s\n", WiFi.SSID().c_str(), WiFi.localIP().toString().c_str());
    startMdns(log);
  } else if (!isConnected && gWasConnected) {
    log.println("Network: WiFi lost, reconnecting");
    gDisconnectedSince = millis();
  }
  gWasConnected = isConnected;

  if (!isConnected && !gWifiManager.getConfigPortalActive() &&
      millis() - gDisconnectedSince > kReopenPortalMs) {
    log.printf("Network: still no WiFi, opening \"%s\" again\n", gPortalName.c_str());
    gWifiManager.startConfigPortal(gPortalName.c_str());
    gDisconnectedSince = millis();
  }

  if (gMdnsStarted) MDNS.update();

  struct tm t;
  if (!gTimeReported && localTime(t)) {
    char buf[32];
    strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
    log.printf("Network: time %s\n", buf);
    gTimeReported = true;
  }
}

bool connected() { return WiFi.status() == WL_CONNECTED; }

bool portalActive() { return gWifiManager.getConfigPortalActive(); }

std::string portalName() { return gPortalName; }

std::string ssid() { return connected() ? std::string(WiFi.SSID().c_str()) : std::string(); }

std::string ip() { return connected() ? std::string(WiFi.localIP().toString().c_str()) : std::string(); }

int rssi() { return connected() ? WiFi.RSSI() : 0; }

std::string hostname() { return gHostname; }

void setHostname(const std::string& hostname) {
  if (hostname == gHostname) return;
  gHostname = hostname;
  WiFi.hostname(hostname.c_str());
  if (gMdnsStarted) {
    MDNS.end();
    gMdnsStarted = MDNS.begin(gHostname.c_str());
    if (gMdnsStarted) MDNS.addService("http", "tcp", 80);
  }
}

void forgetWifi() { gWifiManager.resetSettings(); }

void configureTime(const std::string& timezone, const std::string& ntpServer) {
  configTime(timezone.c_str(), ntpServer.c_str());
}

bool localTime(struct tm& out) {
  time_t now = time(nullptr);
  if (now < 1700000000) return false;  // not synced yet (2023)
  localtime_r(&now, &out);
  return true;
}

}  // namespace network
