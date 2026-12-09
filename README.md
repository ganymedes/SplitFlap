# SplitFlap

ESP8266 based controller for split flap display modules. The code is all-in-one, meaning each module runs the same code, but in different modes set in EEPROM. The master runs the web server and controls the first unit, and each other unit acts as an I2C slave to control its own unipolar stepper motor.

## Video!

[![Splitflap Display in Action!](https://img.youtube.com/vi/YFdsrr4tarE/maxresdefault.jpg)](https://www.youtube.com/watch?v=YFdsrr4tarE)

## Attribution
This design is mostly [David Königsmann's fantastic design](https://github.com/Dave19171/split-flap) with changes to improve printability, improve durability, or reduce filament use. Specifically the unit has been reduced to 8 characters so it could be printed on an Ender 3 V2. That said, most of the changes are just personal preference, and hats off to David for his great design.

## Printing
Ready-to-print files for a **10-character** display are in [models/print](models/print/README.md). They use David's original 10-character case, the reinforced frame and rotors from this repo, and David's flaps with `Ä Ö Ü` (his umlaut-free alternative is included; see that folder's notes on firmware support). That folder has the quantities and print notes. The case pieces are up to about 241 mm long, so they need a bed larger than an Ender 3 V2's.

The 8-character version described above is still available as a single assembly in [models/AssemblyWithChanges.step](models/AssemblyWithChanges.step).

## Electronics
The name of the game is low-cost, and ease of construction. Not that David's design isn't already low cost, but I am a cheapskate. Each module's BOM is very low, making use of the ULN2003 that you usually get with your 28BYJ-48 steppers (as with David's) but instead of having an Arduino Nano for each, along with an ESP01, each module only uses a single ultra-cheap Wemos Lolin D1 Mini V4 (any version with the ESP8266EX, without the metal sheild, will work). The rest is just support components, and everything is through-hole mounted. 

## Software
The main difference between the two projects is in the software. Since David's module was split into two MCUs, on two different architectures, he had to maintain two different codebases. Therefore I chose to unify mine, not just for ease of programming (and debugging) but also easy of maintenance. Since everything is software controlled, including the I2C address, one only has to connect to Serial over USB on the master, or on the unit itself, to change any running parameters they want. 
Similarly, the web interface does a few things for you. There is a frontend to change what's displayed, and to change, for example, the timezone and date formating. However, there is also a RESTful API available if someone wanted to make their own front end.
Finally, indeed the software uses the Arduino platform code, but rather than being an Arduino project, it is a PlatformIO project. This was important for organization, since the way Arudino mangles up your code means compartmentalizing is often impossible.

A rewrite of the firmware is in progress, see [Firmware rewrite](#firmware-rewrite-work-in-progress). Everything else in this README describes the current firmware.

## Firmware rewrite (work in progress)
The new firmware is in [src/v2](src/v2), with its hardware-independent parts in [lib/sfcore](lib/sfcore) (unit tests: `pio test -e native`). It is a separate PlatformIO environment, `rewrite`, so `pio run` still builds the current firmware. The rewrite replaces it once it can do everything the current firmware does.

**Works so far:**
- **Module:** motor and hall sensor, serial console, status LED, and the module's side of the I2C bus for the coming master.
- **Master:** WiFi setup, network name, time (NTP), web page, REST API and firmware upload over WiFi. It drives the other modules over I2C: finds them, sets their order with the order wizard, and sends them their flaps.
- **Debugging on the web page:** each module's state, hall sensor and bus counters, *Identify*, test flaps for one module or the whole row, the zero offset in half flaps, jog, and a log of the master's messages.
- **Updating the modules' firmware from the master** over WiFi (*Update modules*, see [Updating the modules](#updating-the-modules)). Added 2026-12-09 and tested on the row of 10: all 9 modules in 3 minutes, with their settings kept. Close the web page before you upload firmware to the master.

Tested on hardware so far: the master and one module on the bench with short wires and no pullups, then a row of 7 modules with motors and flaps, then the whole row of 10 (finding the modules, status and info replies, zero offsets, drive mode, order wizard, sending the flaps). The web page's debugging tools (added 2026-12-07) are tested on that row: the new columns, *Identify*, a test flap and *End test*, jog, *Zero here* and the live magnet reading, the log, and *Test the row* with every flap (all 10 modules followed, no stalls) with the position digits and with the same flap (`A` on all 10).

**Flash it** over USB, with 12 V on 12VIN for the motor and the converter's output unplugged (see [Power](#power)), then open the serial console at 115200 baud. The web page is built into the firmware, so there's no `uploadfs` step:

```
pio run -e rewrite -t upload
pio device monitor -e rewrite
```

At power-on the module turns until the magnet passes the hall sensor, then shows the blank flap. If the magnet doesn't come within about 1⅛ turns, or the motor misses its flap, the module searches for the magnet once more; if that fails too, it stops and reports *stalled* until you type `calibrate`.

Each turn between two magnet passes is measured, and the module uses the measured steps per turn (28BYJ-48 motors differ: about 2038 or 2048).

**Serial commands** (`help` lists them):

| Command | Does |
|---|---|
| `status` | Build, chip ID, role, position, I2C address, motor state, settings, hall sensor |
| `flap <0-44>` | Turn to a flap by number (0 = blank) |
| `show <character>` | Turn to the flap of a character, e.g. `show Ä` (Ä Ö Ü flap set) |
| `calibrate` | Find the magnet again, then show the last flap again; clears a stall |
| `jog <steps>` | Turn a few steps forward |
| `zero [<steps> \| here]` | Show or set the zero offset (steps from the magnet to the blank flap); `here`: the flap shown now is the blank one |
| `speed <1-30>` | Motor speed in rpm (default 15). On our row (drive `full`), 15 works. At 18, a short test went well, but later several modules stalled; at 20, 8 of 10 modules stalled, and some didn't turn at all |
| `drive wave\|full` | One coil at a time or two (default): more torque, about twice the motor current. Our modules need `full`: with `wave`, some drums stopped in the middle of a turn |
| `address <8-119>` | I2C address (a new module picks a random one in 64-119) |
| `position <0-111\|none>` | Place in the row, 0 = leftmost |
| `role module\|master` | Make the board a module or the master; restarts |
| `reboot` | Restart |
| `factory-reset yes` | Erase all settings and restart |

On the master, `help` also lists these:

| Command | Does |
|---|---|
| `text "<text>" [align] [seconds]` | Show a text; align `none`, `left`, `center` (default) or `right`; with seconds only for that long |
| `clock ["<format>"] [align] [seconds]` | Show the time, default `%H:%M` |
| `clear` | Show blanks |
| `net` | WiFi, IP address, web address and time |
| `settings` | Show the display settings |
| `set <setting> <value>` | Change a display setting, e.g. `set width 10`, `set name kitchen` |
| `wifi-reset yes` | Forget the WiFi and restart into the setup network |
| `scan` | Look for the modules on the bus now and list them; moves modules that share an address |
| `modules` | List the modules by position, with the places that have none |
| `order` | Open the order wizard: every module shows a letter (see [Setting up the row](#setting-up-the-row)) |
| `order <letters>` | Save the order, the letters from left to right (`-` for a place without a module); `order cancel` closes the wizard |
| `calibrate-all` | Every module looks for its magnet again |
| `update-modules [stop]` | Give every module that runs another build the master's firmware over WiFi, one after the other (see [Updating the modules](#updating-the-modules)); progress in the log |
| `log [clear]` | The master's recent messages, as in the web page's *Log*; `log clear` empties it |
| `i2c-read <address> [times]` | Read a module's reply and show its bytes (to find bus problems), e.g. `i2c-read 0x09 4` |
| `module <position\|chip> <action>` | Control one module from the master. Actions: `calibrate`, `zero <steps>`, `zero here`, `jog <steps>`, `speed <rpm>`, `drive wave\|full`, `reboot`. Example: `module 3 zero 120`. `jog` and `zero here` work only while the module stands still after finding its magnet |

Settings changed with these commands are saved. The rewrite keeps its settings in a new EEPROM format and doesn't read the current firmware's settings.

**Setting the zero offset:**
1. `zero 0`, then `flap 0`: the motor stops right where it detects the magnet.
2. `jog 20`, then smaller steps, until the blank flap is fully shown. If you go too far, start again at step 1.
3. `zero here` saves this position as the blank flap.
4. Check a few characters, e.g. `show A`, `show M`, `show 9`.

On a display, click *Clear* on the web page first, so the master wants the blank flap on every module too: the master sends a module its flap again if it has another one (`jog` and `zero here` it leaves alone). Or set the offset from the master: type it into the module's *Zero* field on the web page, or `module <position> zero <steps>`. The module turns to its flap again. One flap is about 45 steps (2038 steps / 45 flaps).

**On the web page,** click the module's *Tools*. Pick a test flap (e.g. `A`), then use *−½ flap*, *−1*, *+1* and *+½ flap*: after each change the module shows the blank flap for 6 seconds, then the test flap, until the test ends (10 minutes or *End test*). For the procedure above from the master: set *Zero* to 0, show flap 0 (*Show*), then *Jog* until the blank flap is fully shown, and *Zero here*.

On our first two modules the offset came out at about 91 steps (2 flaps): with offset 0, `A` showed `!` and `B` the blank flap. In our row of 10, the modules first all had 91; one (1673F7) needed 68 (1½ flaps): with 91 it showed `3` instead of `2`, with 46 `!` instead of the blank flap. The position digits test (*Test the row*) then showed `1133456789` instead of `0123456789`: two more modules at 91 showed the next digit, and in a second run a third one did, which had shown the right digit the first time. Our guess: at 91 that module stops right where the next flap falls, and the steps per turn, measured anew on every turn, vary by a few steps. With all ten at 68, two modules (FA3157, 58F0E5) showed the digit before instead. Now eight modules use 68 and those two 91; the test shows `0123456789`, and the blank flap is right on all ten. The letters, shown ten at a time (`ABCDEFGHIJ`, `KLMNOPQRST`, `UVWXYZÄÖÜ!`), were right too, except twice: a module at 68 showed the character before (D7BD1C `Q` instead of `R`, 4D2C53 `T` instead of `U`); shown again on that module alone, from the blank flap, it was right. Some modules were still off now and then, and 80 on all ten didn't work either. So we ran the position digits test with all ten at 70, 80 and 90 and read the digits each time; together with the readings at 68 and 91, that gave each module the range in which it was right, and we set each one to about the middle: 75 (F86231, 1673F7: the next digit at 90), 80 (4D2C53, F89C09, F86F5F, B61C3C, D7BD1C), 85 (FA3157: the digit before at 68) and 88 (58F0E5: the digit before at 70). With these, the nine show `0123456789` and `9999999999` right. 161497 showed `8` or `:` instead of `9` at offsets from 70 to 90, but its letters were always right; our guess is a flap near `9` that sticks, not the offset (not checked yet; it's at 70 for now). So one offset doesn't fit every module; check each one. A quick way: set all modules to the same offset, read the position digits, repeat with a few offsets about 10 steps apart, then set each module to the middle of the offsets at which it was right. If a module shows the next character, lower its offset; if it shows the character before, raise it. Try half a flap (about 23 steps) first, and check the blank flap and a few characters after each change: a whole flap (about 45 steps) can fix one character and put another one off.

**Status LED:** the D1 Mini's blue LED is an error light, on every board:
- **off:** everything works
- **blinks fast** (4 times a second): the motor stalled, so the magnet didn't come. Check the motor and the hall sensor, then type `calibrate` (or click *Calibrate* on the web page). While it looks for the magnet, the LED is off.
- **blinks slowly** (1 second on, 1 second off), master only: no WiFi. It is connecting, or the setup network is open.

A stalled motor comes first. At power-on the LED flickers briefly; that's the ESP8266 starting.

The LED is on D4 (GPIO2), which must not be low while a board starts, or the board doesn't start its firmware (it restarts over and over, and the boot log at 74880 baud shows `boot mode:(2,…)`). The module PCB doesn't connect D4 between modules. When you wire boards on the bench, connect only D1, D2, G and 5V between them: with a wire on D4, a module whose LED blinks keeps the master from starting.

**Reset button:** pressing it 6 times in a row makes the board the master. On the master, 3 or more presses in a row make it forget the WiFi (so 6 presses do that too).

### The master: WiFi and web page
1. Make one board the master: type `role master` in its serial console, or press its reset button 6 times.
2. Without saved WiFi, the master opens its own WiFi network, **SplitFlap-XXXX** (the last 4 hex digits of its chip ID), and shows `WIFI SETUP`. Join it with a phone. A setup page opens (if not, go to http://192.168.4.1). Pick your WiFi, enter the password and save. The master connects, and the setup network closes.
3. Once connected, the master shows its IP address on the flaps, every page twice (on 10 modules `172.16.` and `11.226`, 6 seconds each), then what it showed before. It does this after every start, and when the WiFi comes back with another address.
4. Open **http://splitflap-xxxxxx.local/**, with the chip ID that `status` shows (e.g. `splitflap-4d2c53.local`), or the IP address from the flaps (or from `net`). Once you give the display a name under *Settings* (e.g. `kitchen`), it is **http://splitflap-kitchen.local/**. Give each display its own name.

`.local` names only work inside one network. If the display is on another network than your computer or phone (for example a separate IoT WiFi), use its IP address instead. To keep that address from changing, give the display a fixed IP address in your router.

If the WiFi is gone for 5 minutes, the master opens the setup network again; it closes as soon as the WiFi is back.

The web page shows what's on the display now, and lets you:
- show a text or the time, aligned, permanently or for a few seconds, with a preview of the pages
- see every place of the row and its module, look for modules, set the order, calibrate one module or all, set a module's zero offset, drive and speed, and the speed of all modules at once (a new value shows in grey italics until the module confirms it, usually within a second; if it doesn't within 8 seconds, the page says so and shows the module's value again)
- find problems (see *Debugging* below): identify a module, test flaps, the zero offset in half flaps, jog, and the log
- update the modules' firmware to the master's (*Update modules*)
- change the settings: name, number of modules, flap set (`Ä Ö Ü` or `$ & #`), seconds per page, time zone and time server
- see the firmware, WiFi and memory, restart, forget the WiFi
- run console commands

**Texts:** `|` starts a new line. A text longer than the display is shown page by page, by default 6 seconds per page. A permanent text is saved and shown again after a restart.

**Time:** by default the time zone is Switzerland's (`CET-1CEST,M3.5.0,M10.5.0/3`), from `ch.pool.ntp.org`. Until the time is known, a clock shows `NO TIME`. A clock with seconds (`%H:%M:%S`) works, but with a gap: a drum only turns forward, and from 9 to 0 it passes 36 of its 45 flaps (blank, A–Z, Ä Ö Ü), about 3.2 seconds at 15 rpm. So every 10 seconds the last digit skips 0, 1 and 2 and shows 3 a little late; once a minute the tens digit takes about 3.6 seconds from 5 to 0. The motor of the last digit also runs every second. (Clean seconds would need drums with only digits for those two modules, for example `0123456789` four times plus `01234`; the firmware doesn't support such a flap set yet.)

**Debugging:** the module table shows, for each module:
- *Magnet*: `yes` while the magnet is at the hall sensor (read live, also while the motor stands still)
- *Stalls*: how often the magnet didn't come or the motor missed its flap, since the module's start
- *Rejected*: messages the module rejected since its start (bad CRC, length or command)
- *Missed*: polls without an answer since the last scan (*Find modules*); 3 in a row show the module as *doesn't answer*
- *Last seen*: the module's last answer
- *Running*: time since the module's start, and the restarts the master noticed since the last scan. It notices a restart when the module's uptime or a counter goes back, so a restart within the module's first minute, without stalls or rejected messages, goes unnoticed.
- *State* also says when a module runs other firmware than the master.

After a crash, the log starts with `Started: Exception` and `Crash: exception … at …`, then `Crash: stack …`: the code addresses that were on the stack. To see which functions they are, you need the `firmware.elf` of exactly that build (`.pio/build/rewrite/firmware.elf`; the next build overwrites it):

```
~/.platformio/packages/toolchain-xtensa/bin/xtensa-lx106-elf-addr2line -pfiaC -e firmware.elf <addresses>
```

Give the modules the master's build (*Update modules*, see below). Older module firmware rejects *Jog* and *Zero here* (they count as rejected messages), and reports the magnet only as the motor last saw it while turning.

*Identify* makes that module show `?` for 10 seconds (`!` if it showed `?`), so you can find it on the row. *Tools* opens a row under the module: show a test flap, change the zero offset in half flaps or single steps (see *Setting the zero offset*), jog, *Zero here*, calibrate, restart the module, and its steps per turn and firmware.

*Test the row* shows test flaps on every place of the row: every flap one after the other (2 seconds each by default; the test ends after the last flap), the same flap everywhere, or the last digit of each place's position (0 = leftmost, as in the table). While a test runs, the modules under test are highlighted and a bar shows what runs, with *End test*. A test ends after 10 minutes at the latest, and when the order wizard opens; then the display shows its text again. A module without a position shows the blank flap after its test.

The *Log* lists the master's last 32 messages, newest first: its start and restart reason, WiFi and time, modules found, lost, back, restarted or stalled, rejected messages, and what was changed on the web page (also commands typed into its console). The serial console shows the same lines. The log is kept in memory only, so it starts empty after a restart.

<a id="updating-the-modules"></a>**Updating the firmware over WiFi:** first the master, then the master updates the modules. USB is only needed for a module whose firmware is from before 2026-12-09.

> **Close the Split-Flap web page everywhere first** (computer, phone, tablet). An open page asks the master for its status every 2 seconds, and the master has too little free memory (about 17 KB) for that and an upload at the same time: it can crash in the middle of the upload.

1. Build: `pio run -e rewrite`
2. Close the web page on every device.
3. Upload `.pio/build/rewrite/firmware.bin` to the master, on http://splitflap-xxxxxx.local/update or with
   `curl -m 60 -F "firmware=@.pio/build/rewrite/firmware.bin" http://splitflap-xxxxxx.local/update`.
   It takes about 10 seconds and ends with *Update Success*; then the master restarts.
4. Check that the master runs the new build: the first line of its log shows the build ID. If it's the old one, the upload failed: do step 3 again. If the master doesn't answer any more, switch the power off and on, then do step 3 again.
5. Update the modules: click **Update modules** on the web page, or type `update-modules` on the master's console, or
   `curl -X POST http://splitflap-xxxxxx.local/api/modules/update`.
   It takes about 20 seconds per module; leave the power on until it's done.
6. The log ends with *Update: done, 9 of 9 modules updated*. If a module is missing, start step 5 again: it only updates the modules that still run another build.

*How it works:* every build gets a new random ID, so after the master's update the module table says *other firmware* on the modules. The master gives each of them its own firmware, one after the other. For that, it opens a WiFi of its own, `SplitFlap-update-XXXXXX` (WPA2, a new random password each time, on the same channel as its WiFi), and tells the module over I2C to join it. The module waits until its motor stands still, joins, downloads `/firmware.bin` from the master, checks it (MD5), flashes it and restarts; its settings stay. Meanwhile it takes no flaps and doesn't answer on the bus (the table says *updating its firmware*). While it downloads (about 15 seconds), the master doesn't read the bus, and it answers the web page and the API only with a short *busy* (503). The page then says *a module downloads the firmware* and keeps its last state. The master closes its WiFi after the last module. This only works while the master is on its WiFi.

*Results* (in the log, and in a bar on the web page with *Stop*):
- *updated*
- *too old to update itself*: its firmware is from before 2026-12-09 and rejects the offer. Flash it once over USB.
- *couldn't join the master's update WiFi*: twice, the master offers it a second time by itself
- *failed*: the download or the flashing; the module goes on with its old firmware
- *doesn't answer*

*What we saw on the row of 10 (2026-12-09):*
- Uploads to the master failed 5 times out of 12 while we hadn't closed the web page on purpose, and worked both times after closing it everywhere. After most failures the master restarted by itself with its old firmware; once its web server stopped answering and it needed a power cycle. The crash logs point to the SDK's WiFi code running out of memory. That the open page tips it over is our conclusion from this, not a measurement.
- With the final firmware, the master updated all 9 modules at the first try in 3 minutes. The page was closed and the update was started through the API. With the page open, *Update modules* isn't tested with this firmware yet.
- In the run before, one module couldn't join the update WiFi and worked when the update was started again. That's why the master now offers it twice.

### Setting up the row
The master drives the other modules over the I2C cable. The master board needs the two 4.7 kΩ pullups on SDA and SCL (see [Building Notes](#building-notes)), and every module needs its 12 V.

1. Flash every board with this firmware (each starts as a module) and make one of them the master.
2. Connect them and switch on. About 2 seconds after the start, the master looks for the modules. A new module picks a random address; if two pick the same one, their replies mix, and the master moves them apart.
3. Set every module's zero offset (see *Setting the zero offset* above). Otherwise a module shows another character than its letter in the next step.
4. On the web page, click **Set order** (or type `order` on the master). Every module shows a letter, the master `A`.
5. Type the letters as you see them from left to right, e.g. `CABD`, and click **Save order** (or `order CABD`). Type `-` for a place without a module, or whose flap doesn't move. Each module saves its position and the address for it (0x08 + position). The display's width becomes the number of places typed.

The order stays saved on the modules. Run the wizard again after you swap or add modules; a module whose letter you leave out loses its position. The wizard closes by itself after 10 minutes.

The master sends the whole line to all modules in one message (general call; up to 17 modules per message). It also reads one module's status every 150 ms (a module whose zero offset, speed or drive was just changed 0.2 s after the change, several one after the other, so the table shows the new values at once) and sends a module its flap again if it has another one, for example after it restarted. A module that doesn't answer 3 times in a row shows as *doesn't answer*, a place without a module as *no module*. The master finds a new module by itself within about 20 seconds; *Find modules* (or `scan`) looks at once. If two modules with a position share an address (e.g. one from the other display), *Find modules* makes both forget their position; run the wizard again.

### REST API
The master's API takes and returns JSON. There's no login (meant for a home network), and any web page may call it (CORS). Errors come back as HTTP 400, 404 or 502 with `{"error": "..."}`.

| Method | Path | Does |
|---|---|---|
| GET | `/api/status` | Everything below in one: name, network, time, firmware, display, modules, `orderWizard` (open or not), `test` (the running test, or `null`), `update` (the last update of the modules, or `null`: `running`, `build`, `network` (the update WiFi while it's open), `modules` with `chipId` and `result`: `waiting`, `running`, `updated`, `old firmware`, `no wifi`, `failed`, `no answer`, `stopped`) and `logCount` (log lines since the start; it changes when a line is added) |
| GET | `/api/display` | What's shown: `line`, `pages`, `page`, `permanent`, `temporary` (with `secondsLeft`) |
| POST | `/api/display` | Show a text: `text`, `align` (`none`, `left`, `center`, `right`; default `center`), `seconds` (0 = until changed) |
| POST | `/api/clock` | Show the time: `format` (strftime, default `%H:%M`), `align`, `seconds` |
| POST | `/api/clear` | Show blanks |
| POST | `/api/preview` | Like `/api/display` (add `?kind=clock` for a clock), but only returns the `pages` |
| GET | `/api/settings` | The settings |
| PATCH or POST | `/api/settings` | Change settings: `name`, `width`, `flapSet` (`umlauts` or `symbols`), `pageSeconds`, `timezone`, `ntpServer` |
| GET | `/api/modules` | The master and the modules on the bus: `position`, `address`, `state`, `flap`, `magnet` (at the hall sensor now), `updating` (it took a firmware update offer), `testFlap` (`null` if not under test), `stalls`, `badFrames` (rejected messages), `missedPolls` and `restarts` (since the last scan), `lastSeenSeconds`, `uptimeMinutes`, `missing` (doesn't answer), and `zeroOffset`, `stepsPerRev`, `rpm`, `drive`, `build`, `sameFirmware` (`null` until the master has read them) |
| POST | `/api/modules/scan` | Look for modules now: `found`, `moved`, `unresolved` (addresses that still give mixed replies), `modules` |
| POST | `/api/modules/update` | Give every module that answers and runs another build the master's firmware, one after the other (see [Updating the modules](#updating-the-modules)); returns the `update` object as in `/api/status`, or 409 with the reason |
| POST | `/api/modules/update/stop` | Stop the update: no more modules get it (the module at its turn fails and keeps its firmware) |
| GET | `/firmware.bin` | The master's firmware, as in its flash, with an `x-MD5` header (the modules download it during an update) |
| PATCH | `/api/modules` | Change the master and every module that answers: `rpm` (1–30), `drive` (`wave` or `full`). Returns the chip IDs in `changed` and `failed` |
| PATCH | `/api/modules/{id}` | Change one module: `zeroOffset` (0–4095 steps), `rpm` (1–30), `drive` (`wave` or `full`) |
| POST | `/api/modules/{id}/calibrate` | Calibrate one module |
| POST | `/api/modules/{id}/reboot` | Restart one module |
| POST | `/api/modules/{id}/identify` | The module shows `?` for 10 seconds (`!` if it showed `?`) |
| POST | `/api/modules/{id}/test` | The module shows a test flap: `flap` (0–44) or `text` (one character), `blankSeconds` (0–60: the blank flap first, default 0), `seconds` (1–600, default 600) |
| POST | `/api/modules/{id}/jog` | Turn the module `steps` (1–2000) steps forward; only while it stands still after finding its magnet |
| POST | `/api/modules/{id}/zero-here` | The flap the module shows now becomes the blank one (saves the zero offset); only while it stands still after finding its magnet |
| POST | `/api/test` | Test the row: `pattern` `flaps` (every flap, `seconds` per flap, 1–60, default 2), `same` (one flap everywhere: `flap` or `text`, `seconds` 1–600, default 600) or `positions` (the last digit of each position, `seconds` 1–600) |
| POST | `/api/test/stop` | End every test; the display shows its text again |
| GET | `/api/flaps` | The flap set and the labels of flaps 0–44 |
| GET | `/api/log` | The master's last 32 log lines: `count` (lines since the start) and `events` (`time` or `null` while the time wasn't known, `uptime` in seconds, `text`), oldest first |
| POST | `/api/log/clear` | Empty the log |
| POST | `/api/calibrate` | Calibrate all modules |
| GET | `/api/order` | The order wizard: `active`, and the `letters` shown (`letter`, `role`, `chipId`, `shown`) |
| POST | `/api/order/start` | Open the order wizard: every module shows a letter |
| POST | `/api/order` | Save the order: `{"order": "CAB-D"}`, `?order=CAB-D`, or the letters as a plain-text body |
| POST | `/api/order/cancel` | Close the order wizard without changes |
| POST | `/api/console` | Run a console command (plain-text body); returns its output as text |
| POST | `/api/reboot` | Restart |
| POST | `/api/wifi/reset` | Forget the WiFi and restart into the setup network |
| GET, POST | `/update` | Firmware upload page |

`{id}` is a module's position (`3`) or its chip ID (`4D2C53`). If a module doesn't take a command, the answer is HTTP 502.

`/api/display` and `/api/clock` take the fields as JSON, as query parameters, or (`/api/display` only) the text as a plain-text body. Query parameters win. Examples:

```
curl -X POST http://splitflap-kitchen.local/api/display -H 'Content-Type: application/json' \
     -d '{"text": "Hello world", "align": "left"}'
curl -X POST 'http://splitflap-kitchen.local/api/display?text=Back%20soon&seconds=60'
curl -X POST http://splitflap-kitchen.local/api/display -H 'Content-Type: text/plain' --data 'Hello|World'
curl -X POST 'http://splitflap-kitchen.local/api/clock?format=%25H:%25M'
curl -X PATCH http://splitflap-kitchen.local/api/settings -H 'Content-Type: application/json' -d '{"width": 10}'
curl http://splitflap-kitchen.local/api/status
curl -X PATCH http://splitflap-kitchen.local/api/modules/3 -H 'Content-Type: application/json' -d '{"zeroOffset": 120}'
curl -X POST http://splitflap-kitchen.local/api/order/start
curl -X POST 'http://splitflap-kitchen.local/api/order?order=CABD'
curl -X POST http://splitflap-kitchen.local/api/modules/1673F7/test -H 'Content-Type: application/json' -d '{"text": "A", "blankSeconds": 6}'
curl -X POST http://splitflap-kitchen.local/api/test -H 'Content-Type: application/json' -d '{"pattern": "positions"}'
curl http://splitflap-kitchen.local/api/log
```

## Wire implementation
The ESP8266 core has a bad I2C implementation. I've patched it up manually to keep it from doing weird things, and destabilizing the system, such as doing clock stretching in odd places, or setting SDA low/high immediately before or after toggling SCL. I've also enabled GCALL by means of always responding ACK to address 0. It seems to work, but it is certainly being misused. 

## Ordering the PCB
See [pcb/ORDERING.md](pcb/ORDERING.md) for a step-by-step guide to ordering the module PCB from JLCPCB, assembled except for the D1 Mini. It covers generating the Gerber, BOM and placement files in EasyEDA, every order option, and part matching.

## Guides
Step-by-step guides with photos are in [guides/](guides/). Their sources (HTML, images) are in [guides/src](guides/src/).

| Guide | Covers |
|---|---|
| [Soldering](guides/soldering.pdf) | Fitting the D1 Mini to the module PCB on plug-in headers, the fixes from *Building Notes* below, the USB power rule, multimeter checks, and wiring the 5 V converter |

## Building Notes
The PCB is missing four fixes. They have not been added to the schematic or the PCB, so you add them by hand. The [soldering guide](guides/soldering.pdf) shows where.

| Fix | Boards | Parts |
|---|---|---|
| Reroute the hall sensor from D3 to D0 | Every module | Remove the D3 pin from the D1 Mini's male header before soldering it, add a wire from D3 to D0 |
| Pullup on D0 | Every module | 1 × 10 kΩ from D0 to 3V3 |
| I2C pullups | Master only (one per display) | 2 × 4.7 kΩ, from SDA (D2) and from SCL (D1) to 3V3 |
| Capacitor on the motor driver | Every module | 1 × 10 nF ceramic, 50 V, under the board between pins 8 (GND) and 9 (COM) of the ULN2003 (U4). They are the two chip pins next to the 12V sockets, opposite each other. |

Why each fix is needed:

- **Hall sensor on D0, not D3.** D3 is GPIO0, which the ESP8266 reads at power-on to decide how to boot. If it is low, the chip waits for new firmware instead of starting. The hall sensor pulls its line low whenever the magnet is in front of it, so a module whose drum stopped there would not start. D0 plays no part in booting, and the firmware reads the sensor on D0 (`HALL` in [include/Config.h](include/Config.h)).
- **10 kΩ pullup on D0.** The diode on the PCB keeps the sensor's 5 V away from the 3.3 V input, so the sensor can only pull the line low. Without a magnet nothing pulls the line high, and the input floats and gives random readings. Most ESP8266 pins have a built-in pullup, but D0 does not.
- **4.7 kΩ pullups on SDA and SCL.** All modules share one I2C bus. Each module can only pull the lines low, and the pullups pull them back high. One pair is enough for the whole display. The other modules switch their built-in pullups off in slave mode ([src/main.cpp](src/main.cpp)), so the pullups sit on the master. The built-in ones are too weak for a bus that runs through ten modules and their cables.
- **10 nF on the ULN2003.** dmlambo, who designed this board, lists this fix in [issue #1](https://github.com/dmlambo/SplitFlap/issues/1) of the original repo: "add small cap between com and ground on driver chip (7-10nF)". The issue gives no reason. Our explanation: each time the driver switches a motor coil off, the coil sends a short voltage spike back into the 12 V line through COM (pin 9), and the board has no capacitor on the 12 V line to absorb it. A display without it probably still works. The capacitor is cheap insurance against noise on the lines all modules share.

## Wiring
Each module PCB has six JST-XH sockets. The motor, hall sensor, power supply, converter and connector parts are listed in [pcb/ORDERING.md](pcb/ORDERING.md#parts-jlcpcb-doesnt-assemble).

| Socket | Pins | Connects to |
|---|---|---|
| 12VIN, 12VOUT | 1 = +12 V, 2 = GND | The 12 V supply, and on to the next module, pin 1 to pin 1. The two sockets are wired together. |
| I2C-A, I2C-B | 1 = GND, 2 = +5 V, 3 = SDA, 4 = SCL | The previous and the next module, pin 1 to pin 1. The two sockets are wired together. |
| 5-pin motor socket | 1–4 = coils, 5 = +12 V | The 28BYJ-48 motor. Its plug fits directly. |
| HALL | 1 = GND, 2 = +5 V, 3 = signal | The KY-003 hall sensor. |

Chain the modules: the 12 V supply goes into 12VIN of module 1, each module's 12VOUT goes to the next module's 12VIN, and each I2C-B goes to the next module's I2C-A. The master can be any module. Figure 8 in the [soldering guide](guides/soldering.pdf) shows the whole chain.

### Power
The PCB has no voltage regulator. The 12 V only reaches the motor and the ULN2003. The D1 Mini and the hall sensor run on a separate 5 V line, and every module gets it through the I2C cables.

- **One 12 V → 5 V step-down converter per display.** Use one with a fixed 5 V output, rated 2.5 A or more. Our estimate, not measured: about 80 mA per D1 Mini, with short WiFi peaks above that, so about 1 A for 10 modules. Our pick is the Waveshare DC5-36-TO-DC3V3-5 (SKU 29035; 6–36 V in, 5 V up to 4 A out, set to 5 V from the factory). It sits next to module 1: its input is wired straight to the DC socket, together with the lead to module 1's 12VIN, and its output goes into module 1's free I2C-A (+ to 5V, − to GND). Step 7 of the [soldering guide](guides/soldering.pdf) shows how to make the leads, wire the DC socket and test everything.
- **The 12 V supply** feeds the motors. Our estimate from the datasheet, not measured: a 12 V 28BYJ-48 coil has about 130 Ω, so about 90 mA per coil. With `drive full` (two coils, see [Firmware rewrite](#firmware-rewrite-work-in-progress)) that's about 0.2 A per turning motor, about 2 A when all 10 modules turn at once, plus the converter's share for the 5 V line. With `wave`, half the motor current.
- **Never put 12 V on the 5 V line.** The D1 Mini's 5V pin can't take it.
- **Unplug the converter's output from I2C-A before you plug USB into any D1 Mini.** With the converter on the 5 V line, USB doesn't work. Our test on 2026-11-29 (one module, D1 Mini V4 with USB-C, Waveshare converter in I2C-A, a Mac):
  - USB first, then the 12 V: the D1 Mini dropped off USB.
  - 12 V first, then USB: the Mac didn't detect the D1 Mini at all.
  - USB alone (12 V unplugged, converter still attached): the motor hummed as soon as the firmware started stepping, and the D1 Mini dropped off USB a second later.
  - Converter output unplugged, 12 V on 12VIN, USB: everything worked.

  dmlambo describes the humming in [issue #1](https://github.com/dmlambo/SplitFlap/issues/1): the converter "lets current pass through to the in side of the board when powering from USB, which tries to power the motors". He suggests a diode on the master's 5 V input, which would lower the 5 V line by about 0.4 V. Our explanation of the rest, not measured: the D1 Mini connects its USB 5 V to its 5V pin without blocking the other direction, so the converter's 5 V reaches the USB cable, and the Mac refuses the connection or switches the port off. (We used to advise plugging in the 12 V before USB; the test showed that doesn't work.) Firmware updates don't need USB (see the FAQ).
- **Testing a single module:** unplug the converter's output if it's wired to this module, plug USB into the D1 Mini, which then powers the 5 V line, and connect 12 V to 12VIN for the motor. In a chained display, also unplug the module's I2C cables, so USB only has to power this one D1 Mini.
- **Testing just the motor:** flash [tools/motor_test/motor_test.ino](tools/motor_test/motor_test.ino) from the Arduino IDE (board "LOLIN(WEMOS) D1 R2 & mini"). It turns the motor one full turn as soon as the D1 Mini gets power, with the firmware's pins, direction and speed. The D1 Mini's onboard LED is on while the motor stands still and off while it turns. Press reset to run it again. Afterwards, flash the real firmware again with `pio run -t upload`.

## FAQ
### How do I disconnect my display from the network?
There's a reset button on the left side. Press it three times. This should clear your credentials.

### How do I update my firmware/filesystem?
Go to http://splitflap.local/update.html and put your firmware.bin/littlefs.bin file into the form and press submit. Wait about 30 seconds, or until the form times out. Do not reset your device until you regain contact with it through the web portal, or you might interrupt the update sequence.

### I flashed a new firmware that had a change to the Config structure, and now my display isn't responding
There's a reset button on the left side. Press it six times. This makes the module the master again (it does not toggle). Since six presses also counts as three or more, it clears your WiFi credentials too, so you will have to reconnect it to your network.
