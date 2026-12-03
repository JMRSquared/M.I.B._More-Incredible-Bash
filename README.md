# VAG AutoTech x GOC

VAG AutoTech x GOC adds two things to the virtual cockpit of Volkswagen group
cars with a Harman MIB2 High head unit (MHI2, MHI2Q) or an MIB1 High unit
(MHIG):

- **CarPlay cockpit.** The CarPlay map shows in the virtual cockpit. An iPhone
  on a cable sends the real cockpit map. Through a wireless CarPlay dongle the
  cockpit mirrors the CarPlay screen.
- **Custom virtual cockpit UI.** Press the steering-wheel OK button three
  times quickly in the cockpit's map view to open a menu with five pages: an overview, fuel in %, fuel in
  litres with the ethanol mix, gearbox oil temperature and battery voltage.
  Press OK to close it. You can add or remove each page on its own in GEM,
  without a reboot.

Everything installs from an SD card through the head unit's green engineering
menu (GEM). No extra hardware is needed.

> [!CAUTION]
> This changes system files on the head unit. Connect a charger or keep the
> engine running while installing, never take the SD card out while a script
> runs and never install while driving. Use it only on your own car. There is
> no warranty of any kind. Read [Safety and recovery](docs/troubleshooting.md#safety-and-recovery)
> first.

## Quick start

1. Copy everything in this repository to the root of a FAT32 SD card and put
   it in SD slot 1.
2. First time only: run the card as a software update so the GEM menu gets
   linked. See [Install](docs/install.md#first-time-setup).
3. Open GEM and go to **VAG_AutoTech_x_GOC**.
4. Pick **CarPlay_cockpit** > **3. CarPlay: wired map, dongle mirror**. This
   installs the CarPlay cockpit and the custom virtual cockpit UI together.
5. Reboot the unit from the menu. iPhone: once after installing, tap **Forget
   This Car** in its CarPlay settings and connect again.

## Documentation

| Page | What it covers |
|---|---|
| [Install](docs/install.md) | The SD card, the first-time setup, installing, updating and uninstalling |
| [Menu](docs/menu.md) | Every entry in the GEM menu |
| [Custom virtual cockpit UI](docs/cockpit-ui.md) | The pages, the settings in `instruments.conf` and what each value means |
| [Troubleshooting](docs/troubleshooting.md) | Common problems, logs, safety and recovery |
| [Building](docs/building.md) | Building the player, the vehicle data reader, the tests and the menu |

## Folders

| Folder | What is in it |
|---|---|
| `carplay-cockpit/` | The CarPlay cockpit: installer, hooks, player and settings (`gal_dualscreen.conf`) |
| `cockpit-ui/` | The custom virtual cockpit UI: installer, pages (`instruments.conf`), source and tests |
| `esd/` | The GEM menu and the scripts its entries run |
| `setup/` | The first-time setup that links the menu into GEM and the reboot script |
| `Launcher/`, `metainfo2.txt`, `_Swdlautorun.txt` | What the head unit's software update reads. Their names are fixed by the firmware |
| `tools/` | Generators for the GEM menu |

## License

GPL-3.0. See [LICENSE](LICENSE) and [LICENSES/](LICENSES/).

Not affiliated with or endorsed by Volkswagen AG, Audi AG, Harman or Apple.
CarPlay is a trademark of Apple Inc.
