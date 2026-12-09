#pragma once

// The master's side of the I2C bus (lib/sfcore/src/Protocol.h): sends the
// flaps to all modules at once, reads one module's status at a time, finds
// new modules, and moves modules that share an address.

#include <stddef.h>
#include <stdint.h>

#include <vector>

#include "Console.h"
#include "ModuleTable.h"
#include "Protocol.h"

namespace busmaster {

void begin();

// The flap a module should show, from its status; sf::kUnknownFlap: leave it alone.
using WantedFlap = uint8_t (*)(const sf::ModuleStatus& status);

// Call from loop(). Every 150 ms it reads the status of the next known module,
// looks for a module at one more address, and sends a module the flap that
// `wanted` gives again if it has another one (a missed message, or it just
// started). nullptr: leave the flaps alone (the order wizard shows letters).
// Reports on `log` when a module restarted, stalled or rejected messages.
void update(WantedFlap wanted, sf::Out& log);

// Sends every module its flap of the line in one go (general call).
void broadcast(const std::vector<uint8_t>& line);

// Sends a command to the modules at `address` (sf::kGeneralCallAddress: to
// all). Returns true if a module took it (general call: at least one).
bool send(uint8_t address, sf::BusCommand command, const uint8_t* payload = nullptr, size_t len = 0);

// Reads the module at `address` 0.2 s after the last such call instead of
// waiting for its turn (up to 150 ms per module on the bus); several modules
// one after the other. After a change to its settings, a module sends its
// info reply on that read, so the table has the new values at once.
void readSoon(uint8_t address);

// No reads for `ms` from now. While the master sends a module its firmware,
// reads fail anyway: the module can't answer while it writes its flash, the
// bus is unreliable meanwhile, and every failed read holds up loop().
void pause(uint32_t ms);

struct ScanReport {
  size_t found = 0;                 // modules that answered
  size_t moved = 0;                 // times modules were told to leave a shared address
  std::vector<uint8_t> unresolved;  // addresses that still give mixed replies
};

// Reads every address (about 0.2 s, longer while it moves modules), rebuilds
// the table and moves modules that share an address. Blocks.
ScanReport scan(sf::Out& log);

const sf::ModuleTable& table();

// For finding bus problems: reads `len` bytes from `address` as a status read
// does. Returns the bytes read (0: nobody answered).
size_t readRaw(uint8_t address, uint8_t* buf, size_t len);

}  // namespace busmaster
