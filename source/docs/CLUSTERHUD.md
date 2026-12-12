# ShiftDeck in the head-up display (clusterhud)

[clusterhud](https://github.com/st1ng/clusterhud-service) is a service on the head unit that owns every output to the instrument cluster and the head-up display: the MOST HUD terminal on F-series and MINI cars, SOME/IP on G-series. Apps hand it what they want shown and it decides which app is shown where, so several apps never write to MOST at the same time. BMW's own navigation and warnings always take precedence.

When the service is installed, the standard NBT Evo ShiftDeck shows a shift light in the head-up display while the ShiftDeck page is open: the gear, a shift bar and the RPM figure, nothing else. ShiftDeck has no MOST HUD path of its own, so this replaces nothing. Without the service, ShiftDeck works as before, on the iDrive screen only.

## The picture

One picture on black, drawn by the worker (`src/workers/shift_strip.c`) and sent through clusterhud's bitmap path, which turns it into MOST C05 calls:

- **Size:** 248 x 72 where the display's picture box takes it (MINI F5x HUD), 356 x 96 on the MINI digital cluster. Everything scales by height / 72.
- **Gear** on the left, in a column 52 px wide (at 72 px height), Barlow Condensed Bold 84 px.
- **Shift bar** from x = 66 to the right edge less 2, 8 px from the top, 22 px high, in three zones with 3 px gaps: white `F2F2EC` up to 85 % of the bar, amber `FFB000` to 95 %, red `FF341C` to the end. The unlit part is the track, `2C2C2C`. The bar fills from 3000 RPM (empty) to the shift point (full).
- **RPM figure** in thousands with one decimal, like the tachometer's x1000 r/min scale: 6300 shows `6.3`, 850 shows `0.8` (rounded down to 100 RPM, at most `9.9`). Barlow Condensed Bold 40 px, right-aligned to the end of the bar, its bottom 4 px above the picture's. The setting `rpm_format=full` shows the whole number instead (`6300`, 34 px).

The picture has at most 8 colours, so the service's colour reduction changes nothing. The service encodes it in the unit's format: 0x83 rle16 on the MINI units (blue first on the MINI digital cluster). Measured C05 picture data, without the 4-byte size header:

| State | 248 x 72 | 356 x 96 | 248 x 72, `full` | 356 x 96, `full` |
| --- | --- | --- | --- | --- |
| idle (N, 850) | 3256 B | 6032 B | 3572 B | 6188 B |
| cruising (3rd, 3600) | 3176 B | 4672 B | 3988 B | 5828 B |
| amber (3rd, 6100) | 3252 B | 4724 B | 3944 B | 5800 B |
| near the shift point (2nd, 6300) | 3104 B | 4864 B | 3936 B | 5696 B |
| shift point (2nd, 6600) and limiter phases | 3176 B | 4776 B | 3988 B | 5752 B |
| top gear, bar full (6th, 6500) | 3616 B | 4744 B | 4396 B | 5776 B |

## The shift light

`src/workers/shift_light.c` decides the colours from the readings:

- **White** below 85 % of the bar, **amber** from 85 %: the bar fills in its zone colours, and the gear and the RPM figure turn amber too.
- **Shift point:** the whole bar, the gear and the figure turn red and stay red, without blinking.
- **Anticipation:** the red comes early by the RPM rise rate times (the age of the reading + about 100 ms for the picture to reach the glass + the driver's reaction time, 200 ms by default). The rate is taken over the last five readings, never below zero, and the lead is at most 400 RPM. Falling or steady RPM has no lead.
- **Rev limiter:** at or above the limiter the bar blinks red and dark at 2 Hz. The phase comes from the clock (on and off by 250 ms), so uneven picture delivery still gives a clean blink. The limiter is the shift point + 300 RPM unless the settings name one; ShiftDeck reads no limiter from the DME or the coding. With the blink switched off the bar stays red.
- **Hysteresis:** every boundary (amber, red, limiter) is left only 200 RPM below the threshold that entered it.
- **Per-gear shift points** are optional; a gear without one uses the ShiftDeck shift-light target.
- **Top gear:** no red and no blink, the bar's last zone is drawn amber. The top gear is the one in the settings, or else the highest learnt gear once six gears are known.
- **No warm-up limit.** ShiftDeck reads only RPM and speed (OBD 01 0C and 01 0D), no oil or coolant temperature, so a cold engine gets no reduced limit.

The defaults above are settings; see "Settings" below.

## The gear

ShiftDeck's readings carry no gear, so the worker learns it (`src/workers/shift_gear.c`): when the car moves at 12 km/h or more above 900 RPM and the RPM-to-speed ratio holds within 3 % over six readings, that ratio is a gear candidate. A candidate seen 25 times is a gear; the gears are numbered from the highest ratio down (1 = the shortest gear seen so far, so the numbers settle once every gear has been driven). A steady ratio within 5 % of a learnt one is that gear. The gear shows `-` while shifting or slipping, below 12 km/h, and before the ratio is learnt. Neutral, park and reverse cannot be told from these two readings and show `-` too. The learnt ratios are kept in `/var/opt/hmi/data/ID5/ShiftDeck.gears`, written at most once a minute and when the worker ends.

## Settings

ShiftDeck keeps its own settings in `/var/opt/hmi/data/ID5/ShiftDeck.v2.prefs` (4 bytes: the shift-light target and the speed unit, written by the ShiftDeck menu, outside the plugin folder so a reinstall keeps them). The HUD has its own file next to it, `/var/opt/hmi/data/ID5/ShiftDeck.hud`: plain text, one `key=value` a line, `#` for comments. A missing file, a missing key or a value out of range means the default, and every default is the behaviour described above. The worker reads both files every second, so every change shows in the HUD within a second, without a restart.

In the car, **OPTIONS → Head-up display** on the ShiftDeck page has the switches. Each button changes one setting and writes the whole file back (comments in it are not kept); the text at the top shows the current values. The numbers are edited in the file (over SSH), and the menu keeps them.

| Key | Default | Range | Menu | What it does |
| --- | --- | --- | --- | --- |
| `hud` | `1` | 0, 1 | HUD output on / off | Draw the HUD picture. With 0 the session stays open and holds its area, so switching on shows at once. The service must be installed too (the installer option). |
| `target` | `auto` | `auto`, `hud`, `cluster` | Display | `auto`: the HUD (its `SIDE` area, else `MAP`), the cluster on the MINI digital cluster, which has no MOST HUD. `hud` or `cluster`: only that display; nothing is shown when the car has no picture surface there. |
| `size` | `auto` | `auto`, `248x72`, `216x72`, `356x96`, `288x96` | Picture size: next | `auto`: 356 x 96 on the MINI digital cluster, 248 x 72 elsewhere. Another size is used when the display's picture box holds it, else `auto`. |
| `x_offset` | `0` | -200 .. 200 px | Move picture left / right (10 px) | Moves the picture from the centre of the box, within the positions the unit accepts (the MINI F5x HUD down to x = -158). The MINI digital cluster draws from a fixed origin and ignores it. |
| `max_fps` | `0` | 0 .. 50 | Picture rate: next (0, 5, 10, 20) | At most this many pictures a second; 0 = as fast as the display takes them. |
| `show_gear` | `1` | 0, 1 | Gear on / off | The gear digit. |
| `show_rpm` | `1` | 0, 1 | RPM figure on / off | The RPM figure. |
| `rpm_format` | `thousands` | `thousands`, `full` | RPM figure: 6.3 / 6300 | `thousands`: `6.3` at 40 px, like the tachometer scale; `full`: `6300` at 34 px. Both change only every 100 RPM. |
| `tone_digits` | `1` | 0, 1 | Digits in zone colour | Gear and figure in amber and red with the bar; 0 keeps them white. |
| `start` | `3000` | 1000 .. 8000 | file | RPM where the bar starts filling (at least 500 below the shift point). |
| `shift` | `0` | 0, 2000 .. 9900 | file | The global shift point; 0 = ShiftDeck's shift-light target from its own menu (6000 .. 8000). |
| `shift_gear1` .. `shift_gear8` | `0` | 0, 2000 .. 9900 | file | Shift point in that gear; 0 = the global one. |
| `limiter` | `0` | 0 .. 9900 | file | Rev limiter; 0, or a value not above the shift point, = the shift point + 300. |
| `top_gear` | `0` | 0 .. 8 | file | No red and no blink in this gear; 0 = the highest learnt gear once six are known. |
| `amber_pct` | `85` | 50 .. 100 | file | Where the amber zone starts, in % of the bar; the gear and figure turn amber there. |
| `red_pct` | `95` | 50 .. 100 | file | Where the red zone starts (100 = no red zone). Never before `amber_pct`; a smaller value is raised to it. |
| `anticipation` | `1` | 0, 1 | Early red on / off | Red early by the RPM rise rate. |
| `reaction_ms` | `200` | 0 .. 1000 | file | The reaction time added to the picture's delay for the early red. |
| `lead_max` | `400` | 0 .. 1500 | file | At most this many RPM early. |
| `hysteresis` | `200` | 0 .. 1000 | file | RPM below a zone's threshold before it is left. |
| `limiter_blink` | `1` | 0, 1 | Blink at limiter on / off | Blink at the limiter; 0 = steady red. |
| `blink_hz` | `2` | 1 .. 8 | file | Blink rate. |
| | | | Reset HUD settings | Writes every default. |

There is no cold-engine setting: ShiftDeck reads no oil or coolant temperature.

## Where it goes

The worker (`shift-deck-qnx`) opens one clusterhud session with the app id `shiftdeck` and asks the service which displays and areas take pictures:

1. the HUD's `SIDE` area, if it takes pictures (MINI F5x HUD);
2. else the HUD's `MAP` area;
3. on the MINI digital cluster, whose only picture surface is the cluster's junction view, the cluster's `MAP` area (that car has no MOST HUD).

A car with no picture surface, such as a G-series SOME/IP cluster, gets nothing. The picture is centred in the box the service reports (`chs_bitmap_probe`) and kept inside the positions the unit accepts. On the MINI F5x HUD, `SIDE` and `MAP` share one surface, so ShiftDeck and another app's picture exclude each other; the service decides which one is shown.

## Frame pacing

There is no refresh timer. The worker loop runs about every 20 ms; on each pass it works out the newest state (gear, RPM in 100 RPM steps, colour, bar) and sends a picture only when that state differs from the last picture the service took. While the service is still sending the previous picture to the car it answers busy, and the next pass tries again with whatever is newest then: nothing queues, and the same picture is never sent twice. On a car one C05 call takes about 100 ms, so that sets the picture rate while the RPM changes; a steady reading sends nothing. The `max_fps` setting caps the rate below that.

If a reading is older than 750 ms (the iDrive screen's own limit), the picture is taken down instead of showing an old number; it comes back with the next fresh reading. When the page closes, the plugin stops the worker, which takes its picture down and closes the session.

LaunchDeck reuses the same worker with `--speed-only` and never opens clusterhud. The full-screen ID6 app and the EntryNav2 port have their own copies of the worker and are unchanged.

## When it runs

The plugin starts the worker with `--clusterhud /var/opt/hmi/data/ID5/ShiftDeck.v2.prefs`. The worker then:

1. Checks that the service is installed: `$CLUSTERHUD_HOME/libclusterhud-svc.so`, by default `/var/opt/hmi/data/rw/clusterhud/libclusterhud-svc.so`. If it is absent, nothing else happens.
2. Opens the client library with `dlopen`, as the MOST fallback opens the DSI library. It tries `Plugins/ShiftDeck/libclusterhud.so`, then the service directory's `libclusterhud.so`, then the loader's path. Nothing links against it. A missing library, or one missing a function, leaves ShiftDeck as it was.
3. Opens the session. If no service is running, the library starts the installed one. If the service does not answer within 10 s, the worker closes the session and gives up for that run.
4. Waits whenever nothing can be shown, and never switches the HUD off by itself (only the HUD settings do). On the very first start of the service, its first answer can come before it has found the car (no display takes the picture yet); a refusal of the claim or of a picture, or a box too small, is treated the same way. The worker gives the area back, asks again after 1 s, then 2, 4, 8 and at most 16 s, and at once when the service reports changed capabilities or a restart. A picture refused as busy (the previous one still going out) is simply sent again with the newest state.

The worker logs `clusterhud: ...` lines on stderr. The plugin sends a worker's stderr to `/dev/null`, so the lines appear only when the worker runs by hand.

## Installing the service

The desktop installer has an option, off by default: **ShiftDeck in the head-up display**. It is offered with the ShiftDeck menu on NBT Evo (not for full-screen apps or EntryNav2) and only works in an installer built with the service (below). When it is ticked:

- `libclusterhud.so` goes into the ShiftDeck plugin folder with the rest of ShiftDeck, in the same transaction, so a menu uninstall or rollback takes it too.
- After the menus are published, the service goes into `/var/opt/hmi/data/rw/clusterhud` following clusterhud's install rule (its `docs/INTEGRATION.md`, "Shipping the service with your app"): `libclusterhud-svc.so` and `version` are written only when no service is there or the installed version is lower than the bundled one. A newer service, for example from CarPlay Advanced, stays. An older running service is stopped so that the next client starts the new one. `prefs/` is never touched.
- ShiftDeck registers as `users/shiftdeck`. The file holds the version this installer put in, or nothing when it kept what was there.
- If the service step fails, the menus stay installed and the installer says that ShiftDeck works on the iDrive screen without it.

Uninstalling ShiftDeck removes `users/shiftdeck`. The service and its folder go only when no other app is registered in `users/` and the installed version is still the one this installer put in. Otherwise the service stays for the app that brought it.

## Build and package

`native/build.sh` compiles `src/workers/shift_hud.c`, `shift_strip.c`, `shift_light.c`, `shift_gear.c` and `src/common/clusterhud_bind.c` into `shift-deck-qnx`. The contract header is vendored as `src/common/clusterhud/clusterhud.h` (clusterhud ABI 1, MIT, `third-party/clusterhud-LICENSE`). No clusterhud source is needed for the build.

The worker has no font engine. `tools/shift_hud_glyphs.py` rasterises the gear letters, the digits and the decimal point of Barlow Condensed Bold for both heights and both figure forms into `src/workers/shift_glyphs.h` (4 coverage levels, 2 bits a pixel), with the colour blend table. The generated header is committed; regenerate it only when the font or the sizes change:

```sh
python3 tools/shift_hud_glyphs.py --font BarlowCondensed-Bold.ttf    # needs Pillow
```

Barlow is under the SIL Open Font License 1.1 (`third-party/barlow-OFL.txt`).

The service files come from a clusterhud build (`./build.sh` in a clusterhud checkout writes `plugin/`, freestanding ARMv7 for the unit). Nothing from it is committed here:

- `CLUSTERHUD_LIB=/path/to/plugin/libclusterhud.so native/build.sh` copies the client library to `native/out/libclusterhud.so`.
- `stage-payload.py ... --clusterhud /path/to/plugin` stages `libclusterhud-svc.so`, `libclusterhud.so` and `clusterhud.version` into the desktop installer's payload. Without it, the installer is built without the head-up display option's files and refuses the option.

### Without the QNX SDK

`native/build-clang.sh` builds ShiftDeck's head-unit parts with clang and ld.lld, without qcc or any QNX file, the way nbtevo-carplay-advanced and clusterhud build theirs:

```sh
native/build-clang.sh                                        # out/clang/shift-deck-qnx, out/clang/libShiftDeck.so
CLUSTERHUD_SRC=$HOME/src/clusterhud native/build-clang.sh    # also out/clang/libclusterhud.so (clusterhud's own build.sh)
```

It needs a clang with the ARM target, `ld.lld` (from LLVM or a rustup toolchain; `LLD=` to choose one) and an objdump that reads ARM ELF (`llvm-objdump`, or Apple's `objdump`; `OBJDUMP=`).

- **Headers.** `native/qnx/include` has the few C library declarations these sources use. Each QNX value says where it was checked, mostly against the call sites of the qcc-built `shift-deck-qnx` and `libShiftDeck.so` of the release package (see `qnx/include/README.md`).
- **Libraries.** The parts are linked against soname stand-ins made from `native/qnx/imports.txt`, which lists every symbol a part may import and the head-unit library that exports it. The unit resolves the imports when it loads the part. The NEEDED lists are the qcc build's: the worker `libm.so.2 libsocket.so.3 libc.so.3`, the plugin `libAppFramework.A.so libCoreFramework.A.so libm.so.2 libsocket.so.3 libstdc++.so.6 libc.so.3`. With `NBTEVO_FRAMEWORKS_DIR` set, the plugin is also linked against the real frameworks and must come out byte-identical (stripped).
- **Run time.** `qnx/crt0.S` starts the worker the way qcc's start code does (`_init_libc`, `main`, `exit`). `qnx/rt.c` and `qnx/rt_div.S` hold hidden copies of the helpers clang calls (block copies, integer division, 64-bit integer to double), so no part imports an `__aeabi_*` name.
- **Checks.** The script fails unless each part is a 32-bit ARM EABI5 file of the right type, has exactly the NEEDED list above, has only `R_ARM_RELATIVE`, `R_ARM_GLOB_DAT`, `R_ARM_JUMP_SLOT` and `R_ARM_ABS32` relocations, imports no `__aeabi_*` helper and nothing outside `imports.txt`, and the worker's PT_INTERP is `/usr/lib/ldqnx.so.2`. It prints each part's imports.

Differences from the qcc build: no symbol version on the socket imports (qcc's links ask for `libsocket.so.2`), no RTTI or exceptions in the plugin, and the helpers qcc takes from GCC's static libgcc come from `qnx/rt.c` instead. The other workers and plugins, and `gaugedeck-fileops` (static), are still built only by `native/build.sh` with the SDK. Neither build of ShiftDeck has run on a head unit yet.

## Host tests

`make -C native test` runs:

- `tests/test_shift_strip.py`: the C renderer against reference pictures at both sizes (idle, cruising, amber, near the shift point, shift point, limiter off phase, the full figure form), the top-gear bar without red, and the switches: gear or figure left out, white digits, other zone starts, no red zone.
- `tests/test_shift_hud.c`: the shift light (zones, hysteresis on each boundary, steady red, the limiter blink by the clock, anticipation and its cap, per-gear shift points, the top gear, and each setting that changes them), the HUD settings file (defaults, every range, refused lines, the file the menu writes read back the same), the gear learner (learning, renumbering when a lower gear appears, unsteady ratios, saving and loading), the ShiftDeck settings reader and the picture size per car.
- `tests/test_shift_clusterhud.py`: the worker on a simulated HSFZ gateway with `build/libfake-clusterhud.so`, a stand-in library that logs every call and can keep each picture. It checks the wait for the display on the service's first start (first answers without a display, then CAPS_CHANGED), a refused picture tried again (REFUSED busy, then REFUSED with another code: the area given back and claimed again later), the HUD picture pixel for pixel, the MINI digital cluster size, the HUD settings (output off, another size moved by an offset with the gear hidden and white digits, the cluster as target, the picture-rate cap), steady red at the shift point, the limiter blink, a busy service getting only the newest state, a car with no picture surface, no installed service, no `--clusterhud` switch (LaunchDeck), a missing library, and a service that never answers.

With `CLUSTERHUD_SRC` naming a clusterhud checkout built with `make` (`out/host/clusterhud-svc` and `out/host/libclusterhud.so`), one more test runs the worker against the real service and its `null` back end, playing a MINI F5x HUD and a MINI digital cluster. It checks that the picture reaches the right display and area at the right size and that it is taken down when the worker ends.

```sh
CLUSTERHUD_SRC=$HOME/src/clusterhud make -C native test
```

The desktop installer's Go tests (`go test ./...` in `tools/desktop-installer`) cover the service install and uninstall scripts: no downgrade, a newer service kept, a shared service left in place, a service another installer put in left in place.

### Reference pictures

The pictures in `native/tests/fixtures/shift_strip/` come from the reference renderer the design was approved with (a Pillow script, `strip(W, H, gear, rpm, shift, start, flash_on, aa)`), with these changes: the zone list `(0.0, 0.85, WHITE), (0.85, 0.95, AMBER), (0.95, 1.0, RED)` instead of 0.7 and 0.9; the gear and figure turning amber from a fill of 0.85 instead of 0.7; and the figure in thousands, `rf = font(700, int(round(40 * s))); t = '%.1f' % (rpm // 100 / 10.0)` instead of `rf = font(700, int(round(34 * s))); t = '%d' % (rpm // 100 * 100)`. Each picture is `strip(W, H, gear, rpm, flash_on=..., aa=3)` with the default shift point 6500 and start 3000, saved as PNG: `idle` N 850, `cruise` 3 3600, `amber` 3 6100, `near` 2 6300, `shift` 2 6600, `limiter-off` 2 6600 with `flash_on=False`. `near-full` is 2 6300 with the original figure line (34 px, `%d`), for `rpm_format=full`. All of them match pixel for pixel. Everything the reference renderer does not have (hysteresis, anticipation, the limiter, the top gear) has the C renderer and its tests as the reference.

## Status

- Host-tested only. It has not run on a head unit or in a car.
- The worker and the plugin compile for the unit with `native/build-clang.sh` (no SDK); the files it makes have not been loaded on a head unit or in the emulator. The qcc build (`native/build.sh`) is not compiled in this tree without the licensed toolchain.
- If the ShiftDeck worker is the first clusterhud client after a boot, it starts the service with the worker's environment. That environment has `LD_LIBRARY_PATH` with `/opt/sys/lib`, which the service's MOST back end needs, but not the DSI variables of the media processes. Whether the service then reaches the HUD terminal has not been checked on a car.
- The HUD shows ShiftDeck only while the ShiftDeck page is open, because that is when the worker runs.
- The **Head-up display** menu was checked with a host compile of the plugin only; its buttons and text have not been seen on an iDrive screen.
