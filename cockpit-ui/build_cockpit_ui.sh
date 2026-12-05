#!/bin/bash
# Builds the two cluster screen programs from mib-cluster-map v1.2.15
# (stream-player for CarPlay, vehlog-dash for the vehicle screen) and/or
# VEHLOG.jar for your unit's lsd.jar.
#
# Usage:
#   ./build_cockpit_ui.sh player              # requires docker + qnx65-armv7-toolchain:8.5
#   ./build_cockpit_ui.sh vehlog /path/to/lsd.jar  # requires JDK 8 (javac -source 1.2 -target 1.2)
#   ./build_cockpit_ui.sh carplay             # libcarplay_hybrid.so + libcarplay_mirror.so (docker)
#   ./build_cockpit_ui.sh test                # runs host C++ unit tests with g++
set -euo pipefail

HERE="$(cd "$(dirname "$0")" && pwd)"
OUT="$HERE/bin"
WORK="$HERE/.build"
mkdir -p "$OUT" "$WORK"

cmd="${1:-help}"

# The version the credits page shows, from the package's VERSION file.
printf '/* Written by build_cockpit_ui.sh from VERSION. */\n#define VDASH_VERSION "%s"\n' \
  "`cat "$HERE/../VERSION" 2>/dev/null | head -1`" > "$HERE/src/vdash_version.h"

case "$cmd" in
  test)
    g++ -std=c++11 -Wall -Wextra -o "$WORK/cluster_test" "$HERE/test/cluster_test.cc"
    (cd "$HERE" && "$WORK/cluster_test")
    if command -v javac >/dev/null 2>&1; then
      rm -rf "$WORK/oktest" && mkdir -p "$WORK/oktest"
      javac -d "$WORK/oktest" "$HERE/vehlog/OkTriple.java" "$HERE/test/OkTripleTest.java" \
        "$HERE/vehlog/CarPlayZoom.java" "$HERE/test/CarPlayZoomTest.java" "$HERE/test/stub/VehLog.java"
      java -cp "$WORK/oktest" local.vehlog.OkTripleTest
      java -cp "$WORK/oktest" local.vehlog.CarPlayZoomTest
    else
      echo "OkTripleTest skipped: no javac"
    fi
    ;;
  preview)
    # What vehlog-dash draws, as pictures: every page in every view, from the real renderer.
    DIR="${2:?Usage: $0 preview OUT_DIR}"
    mkdir -p "$DIR"
    g++ -std=c++11 -O2 -Wall -Wextra -o "$WORK/vdash_preview" "$HERE/test/vdash_preview.cc"
    "$WORK/vdash_preview" "$HERE/instruments.conf" "$DIR"
    ;;
  player)
    if ! docker info >/dev/null 2>&1; then
      echo "ERROR: Docker daemon is not accessible for the current user." >&2
      echo "Add your user to the docker group or run with sudo, and ensure qnx65-armv7-toolchain:8.5 is built." >&2
      exit 1
    fi
    if [ ! -d "$WORK/mib-cluster-map" ]; then
      git clone --depth 1 --branch v1.2.15 https://github.com/MacsInSpace/mib-cluster-map.git "$WORK/mib-cluster-map"
    fi
    MCM="$WORK/mib-cluster-map"
    # Always start from upstream's file so an older patch never stays applied.
    git -C "$MCM" checkout -q player/opengl_gpu.cc
    cp "$HERE/src/cluster_view.h" "$HERE/src/carplay_fit.h" "$HERE/src/vehlog_dash.h" "$HERE/src/vdash_font.h" \
      "$HERE/src/splash_art.h" "$HERE/src/logo_art.h" "$HERE/src/credits_art.h" "$HERE/src/vdash_version.h" \
      "$HERE/src/splash_anim.h" \
      "$MCM/player/"
    git -C "$MCM" apply "$HERE/mcm-v1.2.15-opengl_gpu.patch"
    # The VAG Auto Tech and Glen on Cars splash (src/splash_player.h) in place of upstream's.
    git -C "$MCM" checkout -q player/splash.h
    cp "$HERE/src/splash_player.h" "$MCM/player/splash.h"
    # stream-player: the CarPlay picture only (upstream's build, NEON audit included).
    (cd "$MCM" && ./build_local.sh player)
    cp "$MCM/build/stream-player" "$OUT/stream-player"
    sha1sum "$OUT/stream-player" | awk '{print $1}' > "$OUT/stream-player.sha1"
    # vehlog-dash: the same source with -DVEHLOG_DASH; it never decodes video.
    docker run --rm --platform=linux/amd64 -v "$MCM":/work -w /work qnx65-armv7-toolchain:8.5 bash -c '
      export PATH=/opt/qnx650/host/linux/x86/usr/bin:$PATH QNX_HOST=/opt/qnx650/host/linux/x86 QNX_TARGET=/opt/qnx650/target/qnx6
      P=arm-unknown-nto-qnx6.5.0eabi; FF=/work/build/ffmpeg-mini; set -e
      cd /work/player
      $P-g++ -O2 -Wall -DNDEBUG -DVEHLOG_DASH -I$FF -I. opengl_gpu.cc -c -o /work/build/vehlog_dash.o
      $P-g++ /work/build/vehlog_dash.o \
          -Wl,--start-group $FF/libavformat/libavformat.a $FF/libavcodec/libavcodec.a $FF/libavutil/libavutil.a -Wl,--end-group \
          -static-libstdc++ -static-libgcc -lEGL -lGLESv2 -lsocket -lm -o /work/build/vehlog-dash
      $P-strip -s /work/build/vehlog-dash'
    cp "$MCM/build/vehlog-dash" "$OUT/vehlog-dash"
    sha1sum "$OUT/vehlog-dash" | awk '{print $1}' > "$OUT/vehlog-dash.sha1"
    echo "Built: $OUT/vehlog-dash"
    echo "Built: $OUT/stream-player"
    ;;
  carplay)
    # libcarplay_hybrid.so: upstream's cockpit-map hook (harman-f, the same
    # sources and flags as upstream's libcarplay_cluster.so) plus the
    # main-screen mirror, in one library for dio_manager's single preload.
    # A wired iPhone opens the cockpit stream; behind a dongle only the
    # mirror has a picture. libcarplay_mirror.so is the mirror alone.
    [ -d "$WORK/mib-cluster-map" ] || git clone --depth 1 --branch v1.2.15 https://github.com/MacsInSpace/mib-cluster-map.git "$WORK/mib-cluster-map"
    MCM="$WORK/mib-cluster-map"
    CP="$HERE/../carplay-cockpit/carplay"
    cp "$CP/carplay_mirror.c" "$MCM/carplay/carplay_mirror.c"
    # The cockpit map only for an iPhone on the cable after start-up; every
    # other session stock (see the patch).
    git -C "$MCM" checkout -q thirdparty/mhi2_altscreen_carplay/libaltscreen111_gen2.c
    git -C "$MCM" apply "$CP/altscreen-one-install.patch"
    docker run --rm --platform=linux/amd64 -v "$MCM":/work -w /work qnx65-armv7-toolchain:8.5 bash -c '
      export PATH=/opt/qnx650/host/linux/x86/usr/bin:$PATH QNX_HOST=/opt/qnx650/host/linux/x86 QNX_TARGET=/opt/qnx650/target/qnx6
      P=arm-unknown-nto-qnx6.5.0eabi; set -e
      A=thirdparty/mhi2_altscreen_carplay
      $P-gcc -shared -fPIC -mfloat-abi=softfp -O2 -std=gnu99 -Wall -Wextra -I$A/include -DCARPLAY_MIRROR_HYBRID \
          $A/libaltscreen111_gen2.c $A/src/alt111_profile.c $A/src/alt111_control.c \
          $A/src/alt111_video.c $A/src/alt111_resync.c carplay/carplay_launcher.c carplay/carplay_mirror.c \
          -Wl,-soname,libcarplay_hybrid.so -lsocket -o build/libcarplay_hybrid.so
      $P-gcc -shared -fPIC -mfloat-abi=softfp -O2 -std=gnu99 -Wall -Wextra carplay/carplay_mirror.c \
          -Wl,-soname,libcarplay_mirror.so -lsocket -o build/libcarplay_mirror.so
      $P-strip --strip-debug build/libcarplay_hybrid.so build/libcarplay_mirror.so
      echo "--- hybrid exports NvSS:"; $P-nm -D --defined-only build/libcarplay_hybrid.so | grep NvSS
      $P-readelf -d build/libcarplay_hybrid.so | grep -E "NEEDED|SONAME"'
    cp "$MCM/build/libcarplay_hybrid.so" "$MCM/build/libcarplay_mirror.so" "$CP/"
    echo "Built: $CP/libcarplay_hybrid.so"
    echo "Built: $CP/libcarplay_mirror.so"
    ;;
  vehlog)
    LSD_JAR="${2:-}"
    if [ -z "$LSD_JAR" ] || [ ! -s "$LSD_JAR" ]; then
      echo "Usage: $0 vehlog /path/to/lsd.jar" >&2
      echo "Convert your car's /ifs/lsd.jxe (from a backup of the unit) using luka-dev/jxe2jar." >&2
      exit 1
    fi
    if [ ! -d "$WORK/toprr" ]; then
      git clone --depth 1 https://github.com/Toprr/audi-a6-a7-c7-mib2-high-diy-info-database-carplay-cockpit-overlay-vehicle-data-3d-car-model-kzb-mods.git "$WORK/toprr"
    fi
    VL="$WORK/toprr/tools/vehlog"
    cp "$HERE/vehlog/Fuel.java" "$VL/src/local/vehlog/Fuel.java"
    cp "$HERE/vehlog/StreetBlank.java" "$VL/src/local/vehlog/StreetBlank.java"
    cp "$HERE/vehlog/VehLog.java" "$VL/src/local/vehlog/VehLog.java"
    cp "$HERE/vehlog/TelemetryExtra.java" "$VL/src/local/vehlog/TelemetryExtra.java"
    cp "$HERE/vehlog/ScrollPeek.java" "$VL/src/local/vehlog/ScrollPeek.java"
    cp "$HERE/vehlog/OkTriple.java" "$VL/src/local/vehlog/OkTriple.java"
    cp "$HERE/vehlog/CarPlayZoom.java" "$VL/src/local/vehlog/CarPlayZoom.java"
    cp "$HERE/vehlog/Catalog.java" "$VL/src/local/vehlog/Catalog.java"
    cp "$HERE/vehlog/Trace.java" "$VL/src/local/vehlog/Trace.java"
    cp "$HERE/vehlog/ExlapProbe.java" "$VL/src/local/vehlog/ExlapProbe.java"
    cp "$HERE/vehlog/keep_kombi.java" "$VL/build_tools/keep_kombi.java"
    cp "$HERE/vehlog/keep_vehicle.java" "$VL/build_tools/keep_vehicle.java"
    (
      cd "$VL"
      javap -cp "$LSD_JAR" org.dsi.ifc.carkombi.DSICarKombiListener | python3 build_tools/gen_listener.py \
        org.dsi.ifc.carkombi.DSICarKombiListener local.vehlog.KombiListener build_tools/keep_kombi.java src/local/vehlog/KombiListener.java
      javap -cp "$LSD_JAR" org.dsi.ifc.carvehiclestates.DSICarVehicleStatesListener | python3 build_tools/gen_listener.py \
        org.dsi.ifc.carvehiclestates.DSICarVehicleStatesListener local.vehlog.VehicleListener build_tools/keep_vehicle.java src/local/vehlog/VehicleListener.java
      rm -rf build/classes && mkdir -p build/classes
      javac -source 1.2 -target 1.2 -nowarn -bootclasspath "$LSD_JAR" -d build/classes $(find src -name '*.java')
      (cd build/classes && jar cf0M ../VEHLOG.jar org local)
    )
    cp "$VL/build/VEHLOG.jar" "$OUT/VEHLOG.jar"
    sha1sum "$OUT/VEHLOG.jar" | awk '{print $1}' > "$OUT/VEHLOG.jar.sha1"
    echo "Built: $OUT/VEHLOG.jar"
    ;;
  *)
    echo "Usage: $0 {test | preview OUT_DIR | player | carplay | vehlog /path/to/lsd.jar}"
    exit 1
    ;;
esac
