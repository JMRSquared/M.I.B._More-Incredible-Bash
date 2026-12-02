# Notices

VAG AutoTech x GOC is distributed under the GNU General Public License
version 3 (`GPL-3.0.txt`). It contains or is built from the following work,
whose licences require these notices.

| Part | Source and copyright | Licence |
|---|---|---|
| `setup/`, `Launcher/`, `metainfo2.txt`, `setup/bin/`, `setup/gem/GEM412` | M.I.B. (More Incredible Bash), copyright Mr-MIBonk and contributors. The setup scripts are modified versions | GPL-2.0-or-later (`GPL-2.0.txt`) |
| `carplay-cockpit/` and the player source used by `cockpit-ui/` | mib-cluster-map v1.2.15, copyright MacsInSpace, forked from chopinwong01's mhi2-android-auto-video-vc, with work by andrewleech, OneB1t, AMDFX60, kkrvch and other contributors. Modified | GPL-3.0 (`GPL-3.0.txt`) |
| `carplay-cockpit/carplay/` CarPlay hook | mhi2_altscreen_carplay, copyright harman-f. Modified | GPL-3.0 (`GPL-3.0.txt`) |
| `carplay-cockpit/thirdparty/NavActiveIgnore.jar` | Copyright (c) 2019 Chillout, from the MQB Coding MIB2 Toolbox | MIT (`MIT-NavActiveIgnore.txt`) |
| `carplay-cockpit/thirdparty/NavActiveIgnore_Audi.jar` | Audi build by harman-f, as distributed with M.I.B. | GPL-2.0 (`GPL-2.0.txt`) |
| `carplay-cockpit/thirdparty/VCAndroidAuto*.jar` | Copyright (c) 2024 adi961 | MIT (`MIT-VCAndroidAuto.txt`) |
| `cockpit-ui/vehlog/` and `bin/VEHLOG.jar` | Extends the vehlog tool of Toprr's audi-a6-a7-c7-mib2-high-diy-info-database project | GPL-3.0 (`GPL-3.0.txt`) |
| `cockpit-ui/fonts/` and the font data in `cockpit-ui/src/vdash_font.h` | Titillium Web, copyright Accademia di Belle Arti di Urbino | SIL Open Font License 1.1 (`cockpit-ui/fonts/OFL.txt`) |
| FFmpeg 6.1.5, statically linked in `stream-player` and `vehlog-dash` | Copyright the FFmpeg developers | LGPL-2.1-or-later (`LGPL-2.1-FFmpeg.txt`) |

FFmpeg source: the build downloads the unmodified FFmpeg 6.1.5 release from
https://ffmpeg.org/releases/ffmpeg-6.1.5.tar.gz and builds the subset the
player needs (`docs/building.md`). The object files and build scripts needed
to relink the player against another FFmpeg are produced by the same build.

The source of everything above is in this repository or fetched by
`cockpit-ui/build_cockpit_ui.sh`.
