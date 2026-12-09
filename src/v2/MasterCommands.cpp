#include "MasterCommands.h"

#include <ArduinoJson.h>
#include <string.h>

#include <algorithm>

#include "BuildInfo.h"
#include "BusMaster.h"
#include "Events.h"
#include "FlapSet.h"
#include "Master.h"
#include "Module.h"
#include "ModuleOps.h"
#include "Network.h"
#include "OrderWizard.h"
#include "Settings.h"
#include "UpdateModules.h"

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

void printModule(const ops::Info& i, const std::vector<ops::Info>& all, sf::Out& out) {
  const sf::ModuleStatus& s = i.status;
  if (s.position == sf::kNoPosition) {
    out.print("  -  ");
  } else {
    out.printf("%3u  ", s.position);
  }
  out.printf("%-6s  %06X  ", i.isMaster ? "master" : "module", static_cast<unsigned>(s.chipId));
  if (i.isMaster) {
    out.print("      ");
  } else {
    out.printf("0x%02X  ", i.address);
  }
  if (i.missing) {
    out.println("doesn't answer");
    return;
  }
  out.printf("%-8s ", sf::motorStateName(s.state));
  if (s.flap == sf::kUnknownFlap) {
    out.print("flap -     ");
  } else {
    const char* label = sf::flapLabel(s.flap, master::settings().flapSet);
    out.printf("flap %2u \"%s\"", s.flap, label ? label : "?");
  }
  if (i.hasInfo) {
    out.printf("  zero %u, %u steps/turn, %u stalls", s.zeroOffset, s.stepsPerRev, s.stalls);
    if (s.buildId != build::id) out.printf(", other firmware %08X", static_cast<unsigned>(s.buildId));
  } else {
    out.printf("  %u stalls, settings not read yet", s.stalls);
  }
  if (s.position == sf::kNoPosition) {
    out.print(", no position");
  } else if (s.position >= master::settings().width) {
    out.print(", outside the display width");
  } else {
    for (const ops::Info& o : all) {
      if (&o != &i && !o.missing && o.status.position == s.position) {
        out.print(", position twice");
        break;
      }
    }
  }
  out.println();
}

// The modules by position, with the places of the row that have none.
void printModules(sf::Out& out) {
  std::vector<ops::Info> all = ops::list();
  std::stable_sort(all.begin(), all.end(),
                   [](const ops::Info& a, const ops::Info& b) { return a.status.position < b.status.position; });
  const uint8_t width = master::settings().width;
  size_t next = 0;
  for (uint8_t pos = 0; pos < width; pos++) {
    bool any = false;
    while (next < all.size() && all[next].status.position == pos) {
      printModule(all[next++], all, out);
      any = true;
    }
    if (!any) out.printf("%3u  no module\n", pos);
  }
  for (; next < all.size(); next++) printModule(all[next], all, out);
}

void printScan(const busmaster::ScanReport& r, sf::Out& out) {
  out.printf("%u modules on the bus", static_cast<unsigned>(r.found));
  if (r.moved) out.printf(", moved modules away from %u shared addresses", static_cast<unsigned>(r.moved));
  out.println();
  for (uint8_t a : r.unresolved) out.printf("Still mixed replies at 0x%02X: check the cables, or unplug one module\n", a);
}

void printOrderLetters(sf::Out& out) {
  for (const wizard::Entry& e : wizard::entries()) {
    out.printf("  %c  %s %06X%s\n", e.letter, e.isMaster ? "master" : "module", static_cast<unsigned>(e.chipId),
               e.shown ? "" : "  (can't show its letter: calibrate it, or type - for its place)");
  }
}

}  // namespace

void addMasterCommands(sf::Console& console) {
  console.add({"scan", "", "Find the modules on the bus (moves modules that share an address)", 0, 0, true,
               [](const sf::Args&, sf::Out& out) {
                 printScan(busmaster::scan(out), out);
                 printModules(out);
                 return true;
               }});

  console.add({"modules", "", "List the display's modules", 0, 0, true, [](const sf::Args&, sf::Out& out) {
                 printModules(out);
                 return true;
               }});

  console.add({"order", "[<letters> | cancel]",
               "Set the order: without letters every module shows one; then type them from left to right "
               "(- for an empty place)",
               0, sf::kMaxWords - 1, true, [](const sf::Args& a, sf::Out& out) {
                 if (a.count() == 0) {
                   std::string error = wizard::start(out);
                   if (!error.empty()) {
                     out.println(error.c_str());
                     return false;
                   }
                   printOrderLetters(out);
                   out.println("Type the letters as you see them from left to right, e.g. order BAC");
                   out.println("(- for a place without a module, order cancel stops)");
                   return true;
                 }
                 std::string typed;
                 for (size_t i = 0; i < a.count(); i++) typed += a[i];
                 if (typed == "cancel") {
                   wizard::cancel();
                   out.println("Order wizard closed, nothing changed");
                   return true;
                 }
                 std::string error = wizard::finish(typed, out);
                 if (!error.empty()) {
                   out.println(error.c_str());
                   if (wizard::active()) printOrderLetters(out);
                   return false;
                 }
                 printModules(out);
                 return true;
               }});

  console.add({"i2c-read", "<address, e.g. 0x50> [times]", "Read a module's status reply and show its bytes",
               1, 2, true, [](const sf::Args& a, sf::Out& out) {
                 const unsigned long addr = strtoul(a[0], nullptr, 0);
                 uint32_t times = 1;
                 if (addr < sf::kI2cAddressMin || addr > sf::kI2cAddressMax || (a.count() == 2 && !a.getUint(1, 1, 20, times))) {
                   out.println("Address 0x08-0x77, times 1-20");
                   return false;
                 }
                 for (uint32_t t = 0; t < times; t++) {
                   uint8_t buf[sf::kReplySize];
                   const size_t n = busmaster::readRaw(static_cast<uint8_t>(addr), buf, sizeof(buf));
                   if (n == 0) {
                     out.println("no answer");
                     continue;
                   }
                   for (size_t i = 0; i < n; i++) out.printf("%02X ", buf[i]);
                   sf::ModuleStatus st;
                   sf::ReplyKind kind;
                   if (!sf::decodeReply(buf, n, kind, st)) {
                     out.println(" BAD");
                   } else {
                     out.println(kind == sf::ReplyKind::Status ? " status" : " info");
                   }
                 }
                 return true;
               }});

  console.add({"calibrate-all", "", "Calibrate every module of the display", 0, 0, true,
               [](const sf::Args&, sf::Out& out) {
                 ops::calibrateAll();
                 out.println("All modules look for their magnet");
                 return true;
               }});

  console.add({"update-modules", "[stop]",
               "Give every module the master's firmware over WiFi, one after the other (see the log)", 0, 1, true,
               [](const sf::Args& a, sf::Out& out) {
                 if (a.count() == 1) {
                   if (!isWord(a[0], "stop")) {
                     out.println("Usage: update-modules [stop]");
                     return false;
                   }
                   updates::stop(events::log());
                   return true;
                 }
                 const std::string error = updates::start(events::log());
                 if (error.empty()) return true;
                 out.printf("Can't update: %s\n", error.c_str());
                 return false;
               }});

  console.add({"module", "<position|chip> calibrate|zero <steps>|zero here|jog <steps>|speed <rpm>|drive wave|full|reboot",
               "Control one module of the display, e.g. module 3 zero 120", 2, 3, true,
               [](const sf::Args& a, sf::Out& out) {
                 ops::Target t;
                 std::string error = ops::find(a[0], t);
                 if (!error.empty()) {
                   out.println(error.c_str());
                   return false;
                 }
                 const char* what = a[1];
                 uint32_t n = 0;
                 bool ok;
                 if (isWord(what, "calibrate") && a.count() == 2) {
                   ok = ops::calibrate(t);
                 } else if (isWord(what, "reboot") && a.count() == 2) {
                   ok = ops::reboot(t);
                 } else if (isWord(what, "zero") && a.count() == 3 && isWord(a[2], "here")) {
                   ok = ops::zeroHere(t);
                 } else if (isWord(what, "jog") && a.count() == 3) {
                   if (!a.getUint(2, 1, sf::kMaxJogSteps, n)) {
                     out.println("Steps must be 1-2000");
                     return false;
                   }
                   ok = ops::jog(t, static_cast<uint16_t>(n));
                 } else if (isWord(what, "zero") && a.count() == 3) {
                   if (!a.getUint(2, 0, sf::kMaxZeroOffset, n)) {
                     out.println("The zero offset must be 0-4095 steps");
                     return false;
                   }
                   ok = ops::setZeroOffset(t, static_cast<uint16_t>(n));
                 } else if (isWord(what, "speed") && a.count() == 3) {
                   if (!a.getUint(2, 1, sf::kMaxRpm, n)) {
                     out.println("The speed must be 1-30 rpm");
                     return false;
                   }
                   ok = ops::setSpeed(t, static_cast<uint8_t>(n));
                 } else if (isWord(what, "drive") && a.count() == 3 && (isWord(a[2], "wave") || isWord(a[2], "full"))) {
                   ok = ops::setDriveMode(t, isWord(a[2], "full") ? sf::DriveMode::Full : sf::DriveMode::Wave);
                 } else {
                   out.println(
                       "Usage: module <position|chip> calibrate|zero <steps>|zero here|jog <steps>|speed <rpm>|"
                       "drive wave|full|reboot");
                   return false;
                 }
                 if (!ok) {
                   out.println(isWord(what, "jog") || isWord(what, "zero")
                                   ? "The module didn't take it (jog and zero here: only while it stands still)"
                                   : "The module didn't take it");
                   return false;
                 }
                 out.println("Done");
                 return true;
               }});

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

  console.add({"log", "[clear]", "Show the recent log lines (as on the web page), or clear them", 0, 1, true,
               [](const sf::Args& a, sf::Out& out) {
                 if (a.count() == 1) {
                   if (!isWord(a[0], "clear")) {
                     out.println("Usage: log [clear]");
                     return false;
                   }
                   events::clear();
                   return true;
                 }
                 const sf::EventLog& e = events::entries();
                 for (size_t i = 0; i < e.size(); i++) {
                   const std::string time = events::timeText(e.at(i));
                   if (time.empty()) {
                     out.printf("%7lu s  %s\n", static_cast<unsigned long>(e.at(i).ms / 1000), e.at(i).text);
                   } else {
                     out.printf("%s  %s\n", time.c_str() + 11, e.at(i).text);  // the time of day
                   }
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
