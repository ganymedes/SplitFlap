#pragma once

// After a crash, the next start logs where it happened: the exception, and
// the code addresses found on the stack (the functions that called it, and
// some older ones). To find the code, with the build's firmware.elf:
//   xtensa-lx106-elf-addr2line -pfiaC -e firmware.elf <address>...

#include "Console.h"

namespace crashlog {

// Logs the last crash, if this start follows one.
void report(sf::Out& log);

}  // namespace crashlog
