# ShiftDeck in the cluster and HUD (clusterhud)

[clusterhud](https://github.com/st1ng/clusterhud-service) is a service on the head unit that owns every output to the instrument cluster and the head-up display: the MOST HUD terminal on F-series and MINI cars, SOME/IP on G-series. Apps hand it what they want shown and it decides which app is shown where, so several apps never write to MOST at the same time. BMW's own navigation and warnings always take precedence.

When the service is installed, the standard NBT Evo ShiftDeck shows RPM and speed through it while the ShiftDeck page is open. ShiftDeck has no MOST HUD path of its own, so this does not replace anything. It only adds the cluster and HUD output. Without the service, ShiftDeck works as before, on the iDrive screen only.

## What it shows

The ShiftDeck worker (`shift-deck-qnx`) opens one clusterhud session with the app id `shiftdeck`. It claims the `SIDE` area of the cluster and the HUD as a drawing:

| Line | Normal | At or above the shift-light target |
| --- | --- | --- |
| first text line of the area | `6200 RPM` (100 RPM steps) | `SHIFT 6500` |
| second text line | `100 km/h` or `62 mph` | the same |

- The target and units are the ShiftDeck settings (`ShiftDeck.v2.prefs`). The worker reads them again every second, so a change in the menu reaches the cluster and HUD without a restart.
- At the target the drawing is marked urgent (`HIGH`), so the shift indication outranks other apps in that area. The service caps urgency at 15 s with a cool-down of the same length, and the user can switch it off (`urgent_off_shiftdeck`). It never outranks BMW's own output.
- If a reading is older than 750 ms (the iDrive screen's own limit), the drawing is taken down instead of showing an old number. It comes back with the next fresh reading.
- A drawing goes out when its content changes, at most as fast as the area's `refresh_ms` (at least 100 ms). Reaching or leaving the target goes out at once.
- When a line is shorter than the area allows, a shorter form is used (`SHIFT`, the bare number). A number is never cut.
- Where an area also takes polygons, an RPM bar is drawn along its bottom quarter. It is full and in the unit's effect colour at the target. None of today's clusterhud profiles has a polygon `SIDE` area (MOST `SIDE` areas are the two frame-3 text lines), so the bar is tested on the host only.
- On cars whose `SIDE` area takes no drawing, such as G-series SOME/IP clusters, the claim is refused and nothing is shown there. On the MINI F5x HUD, `SIDE` and `MAP` share one surface, so ShiftDeck and a picture in `MAP` exclude each other. The service decides which one is shown.
- When the page closes, the plugin stops the worker. The worker takes its drawings down and closes the session.

LaunchDeck reuses the same worker with `--speed-only` and never opens clusterhud. The full-screen ID6 app and the EntryNav2 port have their own copies of the worker and are unchanged.

## When it runs

The plugin starts the worker with `--clusterhud /var/opt/hmi/data/ID5/ShiftDeck.v2.prefs`. The worker then:

1. Checks that the service is installed: `$CLUSTERHUD_HOME/libclusterhud-svc.so`, by default `/var/opt/hmi/data/rw/clusterhud/libclusterhud-svc.so`. If it is absent, nothing else happens.
2. Opens the client library with `dlopen`, as the MOST fallback opens the DSI library. It tries `Plugins/ShiftDeck/libclusterhud.so`, then the service directory's `libclusterhud.so`, then the loader's path. Nothing links against it. A missing library, or one missing a function, leaves ShiftDeck as it was.
3. Opens the session. If no service is running, the library starts the installed one. If the service does not answer within 10 s, the worker closes the session and gives up for that run.

The worker logs `clusterhud: ...` lines on stderr. The plugin sends a worker's stderr to `/dev/null`, so the lines appear only when the worker runs by hand.

## Build and package

`native/build.sh` compiles `src/workers/shift_hud.c` and `src/common/clusterhud_bind.c` into `shift-deck-qnx`. The contract header is vendored as `src/common/clusterhud/clusterhud.h` (clusterhud ABI 1, MIT, `third-party/clusterhud-LICENSE`). No clusterhud source is needed for the build.

The client library itself comes from a clusterhud build (`./build.sh` in a clusterhud checkout writes `plugin/libclusterhud.so`, freestanding ARMv7 for the unit). To ship it with ShiftDeck, put it in the ShiftDeck plugin folder next to `shift-deck-qnx`. With `CLUSTERHUD_LIB=/path/to/libclusterhud.so`, `native/build.sh` copies it to `native/out/libclusterhud.so`. The desktop installer does not stage it yet, and it does not install the service: today the service comes with another app that uses it, such as CarPlay Advanced. If iDriveDeck ships the service itself, its installer must follow clusterhud's install rule (`docs/INTEGRATION.md`, "Shipping the service with your app"): register under `users/shiftdeck`, never downgrade, and stop an older running service.

## Host tests

`make -C native test` runs:

- `tests/test_shift_hud.c`: the drawing for each kind of area (two lines, one line, short lines, a polygon area, nothing usable) and the settings reader.
- `tests/test_shift_clusterhud.py`: the worker on a simulated HSFZ gateway with `build/libfake-clusterhud.so`, a stand-in library that logs every call. The tests cover both displays, the shift target and units from the settings file, the RPM bar, a cluster that refuses the claim, no installed service, no `--clusterhud` switch (LaunchDeck), a missing library, and a service that never answers.

With `CLUSTERHUD_SRC` naming a clusterhud checkout built with `make` (`out/host/clusterhud-svc` and `out/host/libclusterhud.so`), one more test runs the worker against the real service and its `null` back end playing a MINI F5x HUD. It checks that the `SIDE` drawing reaches the HUD with both lines, that it is taken down when the worker ends, and that the cluster, which has no `SIDE` area there, gets nothing.

```sh
CLUSTERHUD_SRC=$HOME/src/clusterhud make -C native test
```

## Status

- Host-tested only. It has not run on a head unit or in a car.
- The QNX build of the worker is not compiled in this tree without the licensed toolchain. `clusterhud_bind.c` and `shift_hud.c` use only calls the worker already makes (`dlopen`, `stdio`, `access`).
- If the ShiftDeck worker is the first clusterhud client after a boot, it starts the service with the worker's environment. That environment has `LD_LIBRARY_PATH` with `/opt/sys/lib`, which the service's MOST back end needs, but not the DSI variables of the media processes. Whether the service then reaches the HUD terminal has not been checked on a car.
- The cluster and HUD show ShiftDeck only while the ShiftDeck page is open, because that is when the worker runs.
