# Menu

Open GEM and go to **VAG_AutoTech_x_GOC**. Entries marked "needs reboot" take
effect after **Reboot unit**.

## VAG_AutoTech_x_GOC

The disclaimer: you install and use this software at your own risk, and VAG
AutoTech and Glen on Cars are not liable for any damage it causes. Press
**Accept** to agree and open the menu. Every screen below is under it.

## Accept

| Entry | What it does |
|---|---|
| Reboot unit | Reboots the head unit after 10 seconds |

## CarPlay_cockpit

| Entry | What it does |
|---|---|
| 1. Status and compatibility check | Shows what is installed and whether this unit is supported |
| 2. Install or update, cable and dongle | An iPhone on the cable gets CarPlay's own cockpit map; a wireless dongle gets the centre-screen picture on the cockpit. Also installs the cockpit screens the custom virtual cockpit UI uses |
| 3. Turn CarPlay in the cockpit off | Takes CarPlay out of the cockpit and keeps the rest |
| 4. Save logs to the SD card | Writes logs to `carplay-cockpit/run_logs/<number>/`. Run it before rebooting |
| 5. Uninstall and restore the original files | Removes the CarPlay cockpit |

### CarPlay_options

| Entry | What it does |
|---|---|
| 1, 2. Cockpit map off / on | Off is needed for some wireless Android Auto adapters |
| 3, 4. Hardware decoder on / off | Android Auto: decodes the video with the unit's decoder. Reconnect the phone afterwards |
| 5, 6. Sharper map on / off | Sends the full cockpit frame |
| 7, 8. Sharpest map 720p / 1080p | Higher resolutions. 1080p needs the hardware decoder |

### CarPlay_support

| Entry | What it does |
|---|---|
| 1, 2. Collect files for a new unit | Copies the files needed to support an unknown firmware. The second one also copies the Java image (55 MB) |
| 3. Show turn-by-turn arrows only | Turn arrows in the cockpit in place of the map |
| 4. Hardware decoder check | Tests the unit's video decoder and writes `carplay-cockpit/logs/hw_check.txt` |

## Virtual_cockpit_UI

| Entry | What it does |
|---|---|
| 1. Status | Shows whether the UI is installed and the live values it reads |
| 2. Install or update | Installs the UI with the pages in `cockpit-ui/instruments.conf` |
| 3. Uninstall | Removes the UI |

### Cockpit_UI_pages

Opened from **Virtual_cockpit_UI**. Adds or removes one page of the cockpit menu
while the UI runs, no reboot needed. A removed page still shows on the
overview. The last page on the roller cannot be removed.

| Entry | What it does |
|---|---|
| Show which pages are on | Lists each page as on or off |
| Overview: add / remove | The overview page |
| Fuel %: add / remove | The fuel level page |
| Fuel in litres and ethanol mix: add / remove | The litres page with the blend table |
| Gearbox oil: add / remove | The gearbox oil temperature page |
| Battery: add / remove | The battery voltage page |
