# Custom virtual cockpit UI

Press the steering-wheel OK button (press the roller) three times quickly
while the cockpit shows the map or CarPlay to open the menu, then turn the
roller to move between pages. The three presses have to fit in 1.5 seconds. A
short press of OK or one press of BACK closes it. While the menu is shut the roller zooms the map
as usual, or CarPlay's own cockpit map while that shows (`carplay_zoom` in
`cockpit-ui/fueloverlay.conf`: on, reverse or off). It never closes by
itself. Holding OK while it shows moves it to the next cockpit view's free
area (large, sport, classic).

The first time the menu opens after a reboot it plays the VAG Auto Tech and
Glen On Cars splash: both logos slide in, a light sweeps across them and the
websites appear under them. After 3 seconds it fades into the page.
`ui_splash=off` in the same file turns that off. CarPlay plays the same splash
each time it comes onto the cockpit, and the SD card setup shows both logos on
the centre screen.

## Pages

| Page | What it shows |
|---|---|
| Overview | Fuel, gearbox oil and battery together, each with its bar and status |
| Fuel | The tank level in %, a bar with 8 blocks like the car's fuel gauge and "Normal" or "Low" (amber below 15 %) |
| Fuel and ethanol mix | The same level in litres (level % of `tank_litres`) and, per ethanol blend, the litres of ethanol fuel to add so the whole tank becomes that blend |
| Gearbox oil | Temperature in °C, red from 110 °C up ("Too hot") |
| Battery | Voltage, red below 12.0 V ("Low") |
| Credits | Always the last page: VAG Auto Tech & Glen On Cars, the disclaimer, support, the version and both websites with their logos. It cannot be removed |

A value the car has not sent, or one older than 10 seconds, shows "-". The UI
only shows values the car reports, with units the car defines. It never
estimates.

## Adding and removing pages

**Virtual_cockpit_UI** > **Cockpit_UI_pages** has an add entry and a remove
entry for each page: Overview, Fuel %, Fuel in litres and ethanol mix,
Gearbox oil and Battery. The UI picks the change up within a second, so no
reboot is needed. The first entry shows which pages are on.

- A removed page leaves the roller, but the overview keeps showing its value.
  To take a value off the overview too, remove the overview page.
- The last page on the roller cannot be removed. To remove the whole UI use
  **Virtual_cockpit_UI** > **3. Uninstall**.
- Pages you removed stay removed when you run **2. Install or update** again.
- These entries need the UI installed once with this version, because older
  installs have no page names.

## Changing the pages

The pages are in `cockpit-ui/instruments.conf`, one line per page in roller
order:

```text
label | key | decimals | unit | style      #id=name
```

The `#id=` names the page for the add and remove entries. A removed page has
the word `hidden` at the end of its style field.

The comments at the top of the file explain each field, the styles (`fuel`,
`mix`, `temp`, `battery`, `overview`) and the values the car sends. To change
a page, edit the file on the card, run **Virtual_cockpit_UI** > **2. Install
or update** and reboot.

The ethanol mix settings are in the same file:

| Setting | Meaning |
|---|---|
| `tank_litres` | Tank size in litres, 55 by default |
| `ethanol_percent` | Ethanol in the fuel you add, 95 for E95 |
| `petrol_ethanol_percent` | Ethanol in the pump petrol already in the tank, 0 for E0 |
| `blends` | The blends to show, for example `10 15 20 30 40 85` |
| `reverse=1` | Turns the roller direction round |

## Placement

`cockpit-ui/fueloverlay.conf` holds the part of the cockpit the driver can see
in each view (`large_rect`, `sport_rect`, `classic_rect`) and how the CarPlay
picture is fitted (`mirror_layout`). The values are measured on an Audi RS3
8V2. The cockpit reports when the VIEW button changes to or from the large
map. It cannot tell sport from classic, so hold OK while the menu shows until it
sits in the free area of your view.
