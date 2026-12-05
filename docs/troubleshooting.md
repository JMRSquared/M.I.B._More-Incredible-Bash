# Troubleshooting

## Common problems

| What you see | What to do |
|---|---|
| GEM has no **VAG_AutoTech_x_GOC** entry | Run the [first-time setup](install.md#first-time-setup). A firmware update removes the menu link |
| The cockpit shows the car's own map | Check the cockpit is in map view. Unplug the phone, wait ten seconds and plug it in again |
| CarPlay works on the centre screen through a dongle, but the cockpit keeps the car's map | Run **CarPlay_cockpit** > **2. Install or update, cable and dongle** and reboot |
| A dongle connects, then drops every few seconds | In the dongle's own app turn automatic standby off and update its firmware |
| The cable connects and drops at once, or the cockpit shows the centre-screen picture with a cable | The phone was plugged in while the unit was starting. CarPlay reconnects once by itself about 65 seconds after start-up. If the mirror stays, unplug the cable and plug it in again |
| The roller zooms the CarPlay cockpit map the wrong way | Set `carplay_zoom=reverse` in `cockpit-ui/fueloverlay.conf` and run **Virtual_cockpit_UI** > **2. Install or update** |
| CarPlay leaves the cockpit and the car's map comes back | Three quick presses of the steering-wheel BACK button switch the cockpit between the car's map and CarPlay. Press BACK three times again to get CarPlay back |
| The map goes blank when a route starts, or the cockpit says "navigation on mobile device is active" | NavActiveIgnore is not loaded. Set `CLUSTERMAP_ADD_NAVIGNORE=1` in `carplay-cockpit/gal_dualscreen.conf` and install again |
| Black cockpit with the hardware decoder on | **CarPlay_options** > **4. Hardware decoder off** |
| The menu does not open | Press OK three times within 1.5 seconds while the cockpit shows the map. If it still does not open, run **Virtual_cockpit_UI** > **1. Status**. It shows whether the UI is installed and the live values it reads |
| The menu is cut off by a dial | Hold OK while the menu shows to move it to the next cockpit view |
| The centre screen stays black after a reboot | See [Safety and recovery](#safety-and-recovery) |

## Support

DM GlenOnCars on Facebook, with the logs described below.

## Logs

Run **CarPlay_cockpit** > **4. Save logs to the SD card** before rebooting.
The logs land in `carplay-cockpit/run_logs/<number>/` on the card. They can
contain phone names and Bluetooth addresses, so check them before sharing.

## Fault B201A00

Any software update from an SD card can log `B201A00 Check Software Version
Management` in the head unit (5F), even when nothing is installed.
Uninstalling does not clear it. A workshop can clear it with a diagnostic
tool's installation-change confirmation.

## Safety and recovery

The installer:

- refuses firmware it does not know before anything is written
- edits only two existing system files (the smartphone start-up configuration
  and the Java start-up script `lsd.sh`), writes each new version to a
  separate file, checks it and only then moves it into place
- keeps the originals on the unit and on the card

If the centre screen stays black after a reboot, the Java interface did not
start and GEM is not available. You then need a shell on the unit (SSH or the
serial console) to put the previous start-up script back:

```sh
mount -uw /mnt/app
ls -t /mnt/app/eso/hmi/lsd/lsd.sh.before_* /mnt/app/eso/hmi/lsd/lsd.sh.fueloverlay.bak
cp <the newest file from the list> /mnt/app/eso/hmi/lsd/lsd.sh
```

Then reboot. If the phone connection itself does not start, the original
start-up configuration is
`/mnt/system/etc/eso/production/smartphone_integrator.json.gal-dualscreen.original`,
and a copy is in `carplay-cockpit/backups/` on the card.

## Adding a new unit

On a firmware the CarPlay cockpit does not know, the installer installs
nothing. **CarPlay_support** > **1. Collect files for a new unit** copies what
is needed to add it to `carplay-cockpit/profiles.conf`. See
[Building](building.md#adding-a-firmware).
