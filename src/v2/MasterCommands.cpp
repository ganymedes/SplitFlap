#include "MasterCommands.h"

#include <ArduinoJson.h>
#include <string.h>

#include "Master.h"
#include "Module.h"
#include "Network.h"
#include "Settings.h"

namespace {

bool isWord(const char* a, const char* b) { return strcmp(a, b) == 0; }

void printDisplay(sf::Out& out) {
  const sf::DisplayEngine& e = master::engine();
  out.printf("Showing \"%s\"", master::lineText(e.line()).c_str());
  if (e.pages().size() > 1) out.printf(" (page %u of %u)", static_cast<unsigned>(e.pageIndex() + 1),
                                       static_cast<unsigned>(e.pages().size()));
  out.println();
}

// text/clock: [align] [seconds] after the text
bool runDisplay(sf::ContentKind kind, const sf::Args& a, sf::Out& out) {
  sf::QueryParams q;
  if (a.count() > 0) q.emplace_back(kind == sf::ContentKind::Clock ? "format" : "text", a[0]);
  if (a.count() > 1) q.emplace_back("align", a[1]);
  if (a.count() > 2) q.emplace_back("seconds", a[2]);
  sf::DisplayRequest r;
  std::string error = sf::parseDisplayRequest(kind, "", "", q, r);
  if (!error.empty()) {
    out.println(error.c_str());
    return false;
  }
  master::display(r);
  printDisplay(out);
  return true;
}

}  // namespace

void addMasterCommands(sf::Console& console) {
  console.add({"text", "\"<text>\" [none|left|center|right] [seconds]",
               "Show a text (| starts a new line); with seconds: only that long", 1, 3, true,
               [](const sf::Args& a, sf::Out& out) { return runDisplay(sf::ContentKind::Text, a, out); }});

  console.add({"clock", "[\"<format>\"] [align] [seconds]", "Show the time, e.g. clock \"%H:%M\" (strftime)", 0, 3,
               true, [](const sf::Args& a, sf::Out& out) { return runDisplay(sf::ContentKind::Clock, a, out); }});

  console.add({"clear", "", "Show blanks", 0, 0, true, [](const sf::Args&, sf::Out& out) {
                 master::clear();
                 printDisplay(out);
                 return true;
               }});

  console.add({"net", "", "WiFi, address and time", 0, 0, true, [](const sf::Args&, sf::Out& out) {
                 if (network::portalActive()) {
                   out.printf("WiFi setup: join the network \"%s\"\n", network::portalName().c_str());
                 } else if (network::connected()) {
                   out.printf("WiFi %s (%d dBm), IP %s\n", network::ssid().c_str(), network::rssi(),
                              network::ip().c_str());
                 } else {
                   out.println("WiFi: not connected");
                 }
                 out.printf("Web: http://%s.local/\n", network::hostname().c_str());
                 struct tm t;
                 if (network::localTime(t)) {
                   char buf[24];
                   strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", &t);
                   out.printf("Time %s (%s)\n", buf, master::settings().timezone.c_str());
                 } else {
                   out.println("Time: not known yet");
                 }
                 return true;
               }});

  console.add({"settings", "", "Show the display settings (JSON)", 0, 0, true, [](const sf::Args&, sf::Out& out) {
                 out.println(sf::settingsToJson(master::settings()).c_str());
                 return true;
               }});

  console.add({"set", "<name|timezone|ntpServer|width|flapSet|pageSeconds> <value>", "Change a display setting",
               2, 2, true, [](const sf::Args& a, sf::Out& out) {
                 JsonDocument doc;
                 const bool number = isWord(a[0], "width") || isWord(a[0], "pageSeconds");
                 uint32_t n;
                 if (number) {
                   if (!sf::parseUint(a[1], 0, 100000, n)) {
                     out.printf("%s must be a number\n", a[0]);
                     return false;
                   }
                   doc[a[0]] = n;
                 } else {
                   doc[a[0]] = a[1];
                 }
                 std::string json;
                 serializeJson(doc, json);
                 std::string error = master::patchSettings(json);
                 if (!error.empty()) {
                   out.println(error.c_str());
                   return false;
                 }
                 out.println(sf::settingsToJson(master::settings()).c_str());
                 return true;
               }});

  console.add({"wifi-reset", "yes", "Forget the WiFi and restart into the setup network", 1, 1, true,
               [](const sf::Args& a, sf::Out& out) {
                 if (!isWord(a[0], "yes")) {
                   out.println("Type: wifi-reset yes");
                   return false;
                 }
                 network::forgetWifi();
                 module::rebootSoon();
                 return true;
               }});
}
