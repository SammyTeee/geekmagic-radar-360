# GeekMagic Radar 360

Standalone ESPHome flight radar for the **GeekMagic RD03** with a 360 × 360 round screen. It fetches ADSB.fi traffic over Wi-Fi and draws a sweeping green line over a cached OpenStreetMap background. No PC service or Home Assistant is required after installation.

## Before installing

Confirm the label says RD03. Replacing the stock firmware can be permanent. There is no verified stock recovery image included. Keep power connected through the update. Each device needs its own build with its owner's Wi-Fi, map centre and keys.

## Build on Windows

Use Python 3.11, Git and the standard Windows Arial fonts. In PowerShell run the following from the folder where you want the project.

```powershell
git clone https://github.com/SammyTeee/geekmagic-radar-360.git
cd geekmagic-radar-360
py -3.11 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe configure.py
.\.venv\Scripts\python.exe -m esphome config radar-360.yaml
.\.venv\Scripts\python.exe -m esphome compile radar-360.yaml
```

Enter decimal coordinates for the centre of your map. West longitudes are negative. Setup downloads the map tiles and saves local settings. Keep secrets.yaml and generated firmware private. Re-running configure.py changes the centre and keeps existing passwords. Edit secrets.yaml locally to change Wi-Fi credentials.

## Install on a stock RD03

1. Connect the radar to your network and open its local settings page using its IP address.
2. Choose **Local Firmware Update**. Select the file below using the file picker's filename field. Keep the initial device name radar21en for this installation.
3. Start the update and allow the device to reboot. If the updater rejects the image, stop and verify the model and build.

```text
.esphome\build\radar21en\.pioenvs\radar21en\firmware.ota.bin
```

Open http://radar21en.local/ or the IP address shown by your router. Log in as **admin** using web_password from secrets.yaml. Future uploads use ESPHome OTA and the saved ota_password.

```powershell
.\.venv\Scripts\python.exe -m esphome run radar-360.yaml --device radar21en.local
```

## Using the radar

The map faces north. Choose 0.5, 1 or 1.67 km under Radar radius. Two rings mark half and full range. The feed covers 15 nautical miles and lists up to 12 nearby airborne aircraft with fresh positions. A live feed can have zero aircraft within the map.

Short presses cycle through aircraft. The amber bearing line points from the centre to the selection. An arrow at the edge means the aircraft is beyond the displayed radius. The details close after ten seconds. Feed coverage varies. Some aircraft have missing callsigns, speed or altitude.

## Credits

Based on [Scott Bambrick's RD03 work](https://github.com/scottbambrick/esphome-geekmagic-radar-360) under the included MIT licence. Flight data from [ADSB.fi](https://adsb.fi/). Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright).
