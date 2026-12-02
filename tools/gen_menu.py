#!/usr/bin/env python3
"""Writes the GEM menu (esd/Launcher-sda0.esd and esd/Launcher-MHIG-sda0.esd).

GEM reads these files from the SD card through the link setup/setup.sh puts
in the head unit's engdefs folder, so their names and folder must stay. Edit
the menu here and run `python3 tools/gen_menu.py`; the files get CRLF line
endings like the head unit's own esd files.
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SD = "/net/mmx/fs/sda0/esd/scripts/"
RULE = "_" * 75

with open(os.path.join(ROOT, "VERSION")) as f:
    VERSION = f.read().strip()

# (screen id, parent, [items]); an item is ("text", label), ("rule",) or ("run", script, label).
# GEM shows a child screen as a button with its id, so ids are written as titles.
# Ids use underscores: every working esd uses only letters, digits, _, ., = and <>.
MENU = [
    ("VAG_AutoTech_x_GOC", "main", [
        ("text", "VAG AutoTech x GOC %s" % VERSION),
        ("text", "CarPlay in the virtual cockpit and a custom virtual cockpit UI"),
        ("rule",),
        ("text", "Never press Back or take out the SD card while a script runs."),
        ("text", "Connect a charger or keep the engine running while installing."),
        ("rule",),
        ("run", "setup.sh", "Set up this menu again (after a firmware update)"),
        ("run", "reboot.sh", "Reboot unit"),
    ]),
    ("CarPlay_cockpit", "VAG_AutoTech_x_GOC", [
        ("text", "CarPlay cockpit"),
        ("run", "carplay_status.sh", "1. Status and compatibility check"),
        ("run", "carplay_install.sh", "2. Install or update the cockpit map (needs reboot)"),
        ("run", "carplay_carplay_mirror.sh", "3. CarPlay: wired map, dongle mirror (needs reboot)"),
        ("run", "carplay_carplay_dongle.sh", "4. CarPlay: dongle only, stock CarPlay (needs reboot)"),
        ("run", "carplay_carplay_mirror_off.sh", "5. Turn CarPlay in the cockpit off (needs reboot)"),
        ("run", "carplay_savelogs.sh", "6. Save logs to the SD card"),
        ("run", "carplay_uninstall.sh", "7. Uninstall and restore the original files"),
        ("rule",),
        ("run", "reboot.sh", "Reboot unit"),
    ]),
    ("CarPlay_options", "CarPlay_cockpit", [
        ("text", "CarPlay cockpit options"),
        ("run", "carplay_map_off.sh", "1. Cockpit map off (for a wireless Android Auto adapter)"),
        ("run", "carplay_map_on.sh", "2. Cockpit map on (needs reboot)"),
        ("run", "carplay_carplay_off.sh", "3. CarPlay map off (stock CarPlay for a wireless dongle)"),
        ("run", "carplay_carplay_on.sh", "4. CarPlay map on (needs reboot)"),
        ("run", "carplay_hw_on.sh", "5. Hardware decoder on (reconnect the phone)"),
        ("run", "carplay_hw_off.sh", "6. Hardware decoder off (reconnect the phone)"),
        ("run", "carplay_fullframe_on.sh", "7. Sharper map on (needs reboot)"),
        ("run", "carplay_fullframe_off.sh", "8. Sharper map off (needs reboot)"),
        ("run", "carplay_720p.sh", "9. Sharpest map, 720p (needs reboot)"),
        ("run", "carplay_1080p.sh", "10. Sharpest map, 1080p with hardware decoder (needs reboot)"),
    ]),
    ("CarPlay_support", "CarPlay_cockpit", [
        ("text", "CarPlay cockpit support"),
        ("run", "carplay_porting.sh", "1. Collect files for a new unit (quick)"),
        ("run", "carplay_porting_full.sh", "2. Collect files for a new unit with the Java image (55 MB)"),
        ("run", "carplay_tbt.sh", "3. Show turn-by-turn arrows only"),
        ("run", "carplay_hw_check.sh", "4. Hardware decoder check"),
    ]),
    ("Virtual_cockpit_UI", "VAG_AutoTech_x_GOC", [
        ("text", "Custom virtual cockpit UI"),
        ("text", "Turn the steering-wheel roller on the map to open it, press OK to close it."),
        ("run", "cockpit_ui_status.sh", "1. Status"),
        ("run", "cockpit_ui_install.sh", "2. Install or update (needs reboot)"),
        ("run", "cockpit_ui_uninstall.sh", "3. Uninstall (needs reboot)"),
        ("rule",),
        ("text", "Cockpit view the UI is placed for"),
        ("run", "cockpit_ui_view_sport.sh", "4. Sport view"),
        ("run", "cockpit_ui_view_classic.sh", "5. Classic view"),
        ("run", "cockpit_ui_view_large.sh", "6. Large view"),
        ("rule",),
        ("run", "reboot.sh", "Reboot unit"),
    ]),
    ("Cockpit_UI_pages", "Virtual_cockpit_UI", [
        ("text", "Cockpit UI pages"),
        ("text", "Add or remove one page of the roller menu. No reboot needed."),
        ("text", "A removed page still shows on the overview."),
        ("run", "cockpit_ui_page_list.sh", "Show which pages are on"),
        ("rule",),
        ("run", "cockpit_ui_page_add_overview.sh", "Overview: add"),
        ("run", "cockpit_ui_page_remove_overview.sh", "Overview: remove"),
        ("rule",),
        ("run", "cockpit_ui_page_add_fuel.sh", "Fuel %: add"),
        ("run", "cockpit_ui_page_remove_fuel.sh", "Fuel %: remove"),
        ("rule",),
        ("run", "cockpit_ui_page_add_mix.sh", "Fuel in litres and ethanol mix: add"),
        ("run", "cockpit_ui_page_remove_mix.sh", "Fuel in litres and ethanol mix: remove"),
        ("rule",),
        ("run", "cockpit_ui_page_add_gearbox.sh", "Gearbox oil: add"),
        ("run", "cockpit_ui_page_remove_gearbox.sh", "Gearbox oil: remove"),
        ("rule",),
        ("run", "cockpit_ui_page_add_battery.sh", "Battery: add"),
        ("run", "cockpit_ui_page_remove_battery.sh", "Battery: remove"),
    ]),
]


def render(unit):
    out = [
        "#" * 91,
        "#",
        "# VAG AutoTech x GOC: GEM menu for %s units" % unit,
        "# Written by tools/gen_menu.py; edit that file, not this one.",
        "#",
        "#" * 91,
    ]
    for sid, parent, items in MENU:
        out += ["", "screen %s %s" % (sid, parent)]
        for it in items:
            out.append("")
            if it[0] in ("text", "rule"):
                out += ["keyValue",
                        "    value   String sys 0x00000000 0",
                        '    label   "%s"' % (it[1] if it[0] == "text" else RULE),
                        "    poll    0"]
            else:
                out += ["script",
                        '    value   sys 1 0x0100 "%s%s"' % (SD, it[1]),
                        '    label   "%s"' % it[2]]
    return "\r\n".join(out) + "\r\n"


def scripts():
    return sorted({it[1] for _, _, items in MENU for it in items if it[0] == "run"})


if __name__ == "__main__":
    for name, unit in (("Launcher-sda0.esd", "MHI2"), ("Launcher-MHIG-sda0.esd", "MHIG")):
        with open(os.path.join(ROOT, "esd", name), "w", newline="") as f:
            f.write(render(unit))
    missing = [s for s in scripts() if not os.path.isfile(os.path.join(ROOT, "esd", "scripts", s))]
    unused = sorted(set(os.listdir(os.path.join(ROOT, "esd", "scripts"))) - set(scripts()))
    ids = {m[0] for m in MENU}
    orphans = [m[0] for m in MENU if m[1] != "main" and m[1] not in ids]
    print("menu written: %d screens, %d scripts" % (len(MENU), len(scripts())))
    if missing or unused or orphans:
        raise SystemExit("missing scripts %s, unused scripts %s, orphan screens %s" % (missing, unused, orphans))
