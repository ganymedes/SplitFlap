# AGENTS.md

Instructions for AI coding agents working in this repository.

## Git workflow

- After every completed change, commit it and push to `origin` without asking first.
- `origin` is our fork (`github.com/ganymedes/SplitFlap`). Never push to the upstream repository.
- Use small, focused commits with a descriptive message.

## Keep the docs in sync

The docs are `README.md`, the other `.md` files (such as `pcb/ORDERING.md` and `models/print/README.md`) and the PDF guides in `guides/`.

- Every change must leave the docs accurate. When a change affects anything they describe (features, web UI or REST API, serial commands, reset-button behaviour, pins and wiring, PCB fixes, parts, build, flashing or assembly steps, dependencies), update every affected doc in the same commit.
- The same applies to decisions and new findings, even when no code changes. Examples: a PCB fix found in an upstream issue, a measured value, a part choice. Write them into every doc they affect.
- A PDF guide is updated through its HTML source in `guides/src/<name>/`, and then the PDF is rebuilt from it. Commit the source and the PDF together.
- If you notice a doc already disagrees with the code or with what we know, fix the doc (or flag it if the code looks wrong).

## Project

ESP8266 (Wemos D1 Mini) firmware for split-flap display modules, built with PlatformIO (`platformio.ini`, env `d1_mini`). Every module runs the same firmware. The master runs the web server and drives the other modules over I2C.

- `src/`, `include/`: the current firmware (C++ / Arduino framework), env `d1_mini`. Its sources are `src/` without `src/v2/`.
- `src/v2/`: the firmware rewrite (work in progress, README *Firmware rewrite*), env `rewrite`. It is planned in phases; it replaces the current firmware once it can do everything that one does.
- `lib/sfcore/`: the rewrite's hardware-independent logic (namespace `sf`): character set, layout, console, EEPROM config format, I2C protocol, display engine, settings, API request parsing, the master's module table, the order wizard's parsing, the status LED patterns, the test flaps, the event log and the planner for updating the modules' firmware. It must not include Arduino headers (ArduinoJson is fine), so it builds for the ESP8266 and for the unit tests on the computer.
- `web/`: the rewrite's web page (plain HTML, CSS, JavaScript). `tools/embed_web.py` gzips it into `src/v2/WebAssets.cpp` before every `rewrite` build, so it ships inside the firmware.
- `test/`: unit tests for `lib/sfcore` (Unity), one folder per test suite, shared helpers in `test/SfTestHelpers.h`
- `data/`: the current firmware's web frontend, uploaded to the LittleFS filesystem
- `models/`, `pcb/`: 3D models and PCB files
- `guides/`: step-by-step build guides as PDFs (`guides/<name>.pdf`), each built from an HTML source in `guides/src/<name>/`. List every guide in the README's *Guides* section.

## Build

- Build: `pio run` (builds only `d1_mini`, the default env); the rewrite: `pio run -e rewrite`
- Unit tests: `pio test -e native` (needs a C++ compiler on the computer; run them before every commit that touches `lib/sfcore`)
- Upload firmware: `pio run -t upload`, or `pio run -e rewrite -t upload`
- Upload filesystem (`data/`): `pio run -t uploadfs`
- Serial monitor: `pio device monitor` (57600 baud), or `pio device monitor -e rewrite` (115200 baud)

## Gotchas

- `include/moduleVersion.h` is generated before every `d1_mini` build by `randomInt.py`. It holds a random build ID that modules compare to check they run the same firmware. It is gitignored: never commit it and never edit it by hand.
- The rewrite gets its build ID from `tools/build_info.py`, which passes defines to `src/v2/BuildInfo.cpp` only, so a build recompiles that one file.
- `src/v2/` and `include/` both have a `Motor.h`. Inside `src/v2/`, include its own headers with quotes (`#include "Motor.h"`), which finds the file next to the including one first; never include `include/` headers from `src/v2/`. Keep `src/v2/` flat: from a subfolder, `#include "Motor.h"` would find `include/Motor.h` first. For the same reason, give no file in `lib/sfcore` or `src/v2` the name of a header in `include/` (that's why it's `DisplayEngine.h` and `WebApi.h`).
- `src/v2/WebAssets.cpp` is generated from `web/` by `tools/embed_web.py` and gitignored: edit `web/`, never commit or edit that file.
- The ESP8266 I2C slave takes and sends at most 32 bytes per transfer (`TWI_BUFFER_LENGTH` in the core), and its Wire callbacks run between passes of `loop()`, not as interrupts.
- The slave also drops any transfer that isn't finished 10 ms after its start (`twi_timeout_ms` in the core, no setter). At the rewrite's 40 kHz a byte takes 0.33 ms, at the old firmware's 25 kHz 0.55 ms (both measured on the row of 10), and on a read the module holds the clock until its `loop()` has prepared the reply. So writes are at most `kMaxFrameSize` (22) bytes and replies `kReplySize` (15) bytes (`lib/sfcore/src/Protocol.h`). Found on hardware: a 29-byte reply was cut after 19 bytes, and a 19-byte write at 25 kHz never arrived.
- The rewrite's master has only about 17 KB of heap free. When it runs out, the SDK's WiFi code crashes (exception 29 in `memcpy`, called from `ieee80211_setup_ratetable`), because it doesn't check `malloc`. So stream big replies in pieces (`sendJson` in `src/v2/WebApi.cpp`), never hold up `loop()` while web clients wait (their requests pile up in memory), and don't poll the bus while a module downloads its firmware. `src/v2/CrashLog.cpp` logs where a crash happened.
- Before you upload firmware to the rewrite's master over WiFi (`/update`), ask the user to close the Split-Flap web page on every device, and wait for their answer: with a page open, uploads often crashed the master. Upload with a time limit (`curl -m 60`), then check the build ID in `/api/modules`; don't retry in a loop. If the master answers pings but not HTTP, it needs a power cycle. Steps: README, *Updating the firmware over WiFi*. While a module downloads, the API answers 503 *busy*, so don't take that for the end of the update.
- `platformio.ini` uses a patched ESP8266 core (`dmlambo/ESP8266-Arduino-I2C`) for I2C stability. Don't replace it with the stock core.
- Changing the `Config` struct breaks configs already saved in EEPROM on deployed modules (see README FAQ).
- The rewrite's EEPROM format (`lib/sfcore/src/ModuleConfig.cpp`) survives updates as long as fields are only appended to the payload. Never move, resize or remove a field; raise the format version only for an incompatible change, which resets every module's settings.
