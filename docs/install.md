# Install

## The SD card

Format a 2 to 32 GB SD card as FAT32 and copy everything in this repository to
its root, so the card looks like this:

```text
(SD card)
├── carplay-cockpit/
├── cockpit-ui/
├── esd/
├── Launcher/
├── setup/
├── metainfo2.txt
├── _Swdlautorun.txt
└── VERSION
```

Put the card in **SD slot 1** with the other slot empty. Keep the card after
installing: `carplay-cockpit/backups/` on it holds copies of the files the
installer changed.

## First-time setup

The GEM menu is read from the card through a link in the head unit. The
first-time setup makes that link, updates an old GEM to version 4.12 and turns
on developer mode. You need it once and again after every firmware update.

1. Connect a charger or keep the engine running.
2. Start the update from the card. Either rename `_Swdlautorun.txt` to
   `Swdlautorun.txt` so the card starts the update by itself within a few
   minutes, or open the head unit's service screen (hold **MENU**) and pick
   `Software updates/versions` > `Update` > the SD card. On Audi units the
   update menu is **BACK + upper-left button** and needs developer mode in the
   head unit (5F).
3. Let it finish. A "Version back documentation" screen at the end is normal:
   press `Cancel`. The setup renames `Swdlautorun.txt` back to
   `_Swdlautorun.txt` so the card does not start again.
4. Reboot the unit by holding the power button for ten seconds.

What the setup did is in `logs/setup.log` on the card.

If GEM already shows **VAG_AutoTech_x_GOC** you can skip this. Run it again
after a firmware update.

## Installing

Open GEM and go to **VAG_AutoTech_x_GOC**. The first screen is a disclaimer:
you install and use this software at your own risk, and VAG AutoTech and Glen
on Cars are not liable for any damage it causes. Press **Accept** to agree
and open the menu, then pick what you want:

| You want | Menu entry |
|---|---|
| CarPlay in the cockpit (cable and wireless dongle) and the custom virtual cockpit UI | **CarPlay_cockpit** > **2. Install or update, cable and dongle** |
| Only the custom virtual cockpit UI | **Virtual_cockpit_UI** > **2. Install or update** |

Then reboot from the menu. iPhone: once after installing, tap **Forget This
Car** in the phone's CarPlay settings and connect it again.

With the iPhone on a cable the cockpit shows CarPlay's own cockpit map, and
the roller zooms it. A phone that is plugged in while the unit is starting
first gets the centre-screen picture; about 65 seconds after start-up CarPlay
reconnects once by itself and the cockpit then shows CarPlay's own map.
Through a wireless CarPlay dongle the cockpit shows the same picture as the
centre screen. Nothing needs changing between the two. To switch the cockpit
between the car's map and CarPlay, press the steering-wheel BACK button three
times within 1.5 seconds.

## Updating

Copy the new files over the old ones on the card and run the same install
entry again, then reboot. Settings you changed in
`carplay-cockpit/gal_dualscreen.conf` are kept.

## Uninstalling

- **CarPlay_cockpit** > **5. Turn CarPlay in the cockpit off** removes the
  CarPlay part and keeps the rest.
- **CarPlay_cockpit** > **5. Uninstall and restore the original files**
  removes the CarPlay cockpit completely.
- **Virtual_cockpit_UI** > **3. Uninstall** removes the custom virtual cockpit
  UI.

Reboot afterwards. Run **1. Status** before the reboot to check what is still
installed.

## What the installer changes on the unit

| Where | What |
|---|---|
| `/mnt/system/etc/eso/production/smartphone_integrator.json` | Starts the CarPlay hook. The original is kept beside it as `.gal-dualscreen.original` and in `carplay-cockpit/backups/` on the card |
| `/mnt/app/eso/lib/gal_dualscreen/` | The hooks, a helper library, the CarPlay supervisor and a copy of the settings |
| `/mnt/app/navigation/stream-player`, `vehlog-dash`, `cluster_screen.sh` | The CarPlay player, the custom virtual cockpit UI and the script that switches between them. The original player is kept as `stream-player.orig-clustermap` |
| `/mnt/app/eso/hmi/lsd/lsd.sh` and `jars/VEHLOG.jar` | Starts the vehicle data reader. The original script is kept as `lsd.sh.fueloverlay.bak` |
| `/mnt/persist/fueloverlay.conf`, `instruments.conf` | The cockpit UI's settings and pages |
| `/mnt/system/etc/pf*.conf` | One firewall rule that lets the iPhone's cockpit video in over its USB CarPlay link |

The file names on the unit come from earlier versions and stay the same, so
an older install updates and uninstalls cleanly.
