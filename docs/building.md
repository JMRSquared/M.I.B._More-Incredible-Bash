# Building

The files the car runs are already built and in the repository. Build again
only after changing source.

| Built file | Made from | Command |
|---|---|---|
| `cockpit-ui/bin/vehlog-dash` | `cockpit-ui/src/` with the player source | `cockpit-ui/build_cockpit_ui.sh player` |
| `cockpit-ui/bin/stream-player` | The player source with `cockpit-ui/mcm-v1.2.15-opengl_gpu.patch` | `cockpit-ui/build_cockpit_ui.sh player` |
| `cockpit-ui/bin/VEHLOG.jar` | `cockpit-ui/vehlog/` | `cockpit-ui/build_cockpit_ui.sh vehlog /path/to/lsd.jar` |
| `carplay-cockpit/carplay/libcarplay_*.so` | `carplay-cockpit/carplay/*.c` | `cockpit-ui/build_cockpit_ui.sh carplay` |
| `esd/Launcher-sda0.esd`, `esd/Launcher-MHIG-sda0.esd` | `tools/gen_menu.py` | `python3 tools/gen_menu.py` |
| `cockpit-ui/src/vdash_font.h` | `cockpit-ui/fonts/` | `python3 cockpit-ui/tools/gen_vdash_font.py` |
| `cockpit-ui/src/splash_art.h`, `setup/splash/setup.png` | `cockpit-ui/tools/gen_splash_art.py` | `python3 cockpit-ui/tools/gen_splash_art.py` |
| `cockpit-ui/src/credits_art.h` | `cockpit-ui/tools/gen_credits_art.py` | `python3 cockpit-ui/tools/gen_credits_art.py` |

Each build writes a `.sha1` file next to the binary. The build cache lives in
`cockpit-ui/.build/`, which git ignores.

## What you need

- **Player and CarPlay libraries:** Docker with the `qnx65-armv7-toolchain:8.5`
  image. The build clones the player source (mib-cluster-map v1.2.15 from
  GitHub) into `cockpit-ui/.build/mib-cluster-map/`. Its
  `tools/docker_image.sh` builds the toolchain image or loads a saved one
  (`cockpit-ui/.build/docker-images/qnx65-armv7-toolchain_8.5.tar.gz`).
- **VEHLOG.jar:** JDK 8 and the `lsd.jar` of your unit. Convert the unit's
  `/ifs/lsd.jxe` with jxe2jar. The build clones the vehicle data reader
  source it extends into `cockpit-ui/.build/toprr/`. Newer JDKs refuse the
  Java 1.2 target the car needs. Without a local JDK 8, put small `javac`,
  `javap` and `jar` wrappers on `PATH` that run the same tool in the
  `eclipse-temurin:8-jdk` Docker image.
- **Font and splash generators:** Python 3 with Pillow.

## Tests

```sh
cockpit-ui/build_cockpit_ui.sh test              # unit tests of the cockpit UI (host g++, plus javac for the OK press test)
cockpit-ui/build_cockpit_ui.sh preview OUT_DIR   # renders every page in every view as images
python3 tools/gen_menu.py                        # fails when a menu entry has no script
```

## Adding a firmware

`carplay-cockpit/profiles.conf` holds what the CarPlay cockpit knows about
each firmware train, one `train` line each. The comments at the top of the
file describe the fields. A new unit usually needs only a new line there,
made from the files **CarPlay_support** > **Collect files for a new unit**
copies to the card.

## Checking scripts

The scripts run in the head unit's ksh. Check the syntax on a PC with:

```sh
for f in $(git ls-files '*.sh'); do bash -n "$f" || echo "$f"; done
```
