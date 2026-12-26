# GeekMagic Radar 360

[Download the latest RD03 firmware and checksum](https://github.com/SammyTeee/geekmagic-radar-360/releases/latest)

## Using Codex on a Mac

Use Codex on a Mac connected to the radar's home network. Replace the address below with the stock unit's IP address.

> Clone the repo and download the precompiled .ota.bin from the latest GitHub Release. Skip the optional source build. Help me install it from https://github.com/SammyTeee/geekmagic-radar-360 on my GeekMagic RD03 at http://192.168.x.x/. Read the instructions, verify the download checksum and device identity, and use the local firmware update page. Check with me before flashing. Guide me through Wi-Fi setup and setting the location. Verify flight feed status and the 50 km range afterwards.

The device owner needs to join the setup network and supply the router's Wi-Fi details. The manual steps below also work if browser control is unavailable.

## Install from a Mac or Windows browser

**Check the label for GeekMagic RD03 before uploading.** Replacing stock firmware can be permanent. There is no verified stock recovery image included.

1. Download the linked **.bin** file. Leave it in Downloads. You only need a browser.
2. On the same Wi-Fi as the stock radar, open its local IP address. In **Local Firmware Update**, choose the downloaded file and start the update. Leave power connected through the reboot.
3. Join **RD03 Setup** from the Wi-Fi menu. The setup network is open. Stay connected if the computer reports no internet. Open **http://192.168.4.1/** if the setup page does not appear automatically. Choose your 2.4 GHz home network and enter its password.
4. Rejoin the home network and open the IP address on the display using **http://**. The admin panel opens without a login.
5. Enter **latitude,longitude** in **Location** using decimal degrees, for example `51.5074,-0.1278`. Press Return, wait a few seconds, then click **Apply location and restart**. Western longitudes use a minus sign.

Hold the rear button for about one second and release to see the current IP address. Hold again to close. Use the web panel to change the radius and trail. Single taps cycle through nearby aircraft and show their bearing. Double-tap to advance one radar radius preset, wrapping from 50 km to 0.5 km. “Loading photo...” appears only after a thumbnail is found and while it downloads and decodes. **Flight feed** shows whether ADSB.fi responded. Zero nearby aircraft is a valid result. Each radar waits a random 0–20 seconds at startup and polls every 15–20 seconds. If the feed returns HTTP 429, the radar waits at least 60 seconds or the server’s longer Retry-After delay.

**Aircraft selection radius** sets the button search to 25 or 50 km. **Radar radius** controls the local map independently and starts at 25 km on a fresh setup. **Map theme** defaults to Auto, which uses the light map from local sunrise to sunset and the dark map at night. Select Day or Night to override it. The button cycles through up to 12 of the closest aircraft. The device requests a thumbnail from [Airport-Data](https://airport-data.com/api/doc/) using the selected aircraft's Mode-S code. A photo depends on availability and JPEG compatibility. The details remain usable without a match.

The download shows a north-up range grid while it fetches OpenStreetMap tiles over Wi-Fi for the selected radius. The grid stays usable if tiles are unavailable. Loaded maps stay in RAM until reboot. It runs straight from the radar over Wi-Fi. The release source is `download.yaml`. The optional build below embeds the maps so they work offline and draws place names with the same native font as callsigns. The downloadable build marks medium and large airports and small airports with scheduled service using [OurAirports open data](https://ourairports.com/data/). Airport codes appear beside the amber runway symbols at all ranges, including 40 and 50 km.

## Optional street-map build on Windows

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

Enter decimal coordinates for the centre of your map. West longitudes are negative. Setup downloads the map tiles and saves local settings. Keep secrets.yaml and generated firmware private. Re-running configure.py changes the centre and keeps existing Wi-Fi credentials. Edit secrets.yaml locally to change Wi-Fi credentials.

## Install on a stock RD03

1. Connect the radar to your network and open its local settings page using its IP address.
2. Choose **Local Firmware Update**. Select the file below using the file picker's filename field. Keep the initial device name radar21en for this installation.
3. Start the update and allow the device to reboot. If the updater rejects the image, stop and verify the model and build.

```text
.esphome\build\radar21en\.pioenvs\radar21en\firmware.ota.bin
```

Open http://radar21en.local/ or the IP address shown by your router. Future uploads use ESPHome OTA.

```powershell
.\.venv\Scripts\python.exe -m esphome run radar-360.yaml --device radar21en.local
```

## Using the radar

The map faces north. Choose a radius from 0.5 to 50 km under Radar radius. Above 25 km the aircraft feed automatically expands to 50 km. Two rings mark half and full range. The aircraft selection radius defaults to 25 km, can be extended to 50 km, and lists up to 12 nearby airborne aircraft with fresh positions. A live feed can have zero aircraft within the map.

Short presses cycle through aircraft. A blue circle marks UK police callsigns, a purple diamond marks aircraft the feed flags as military, and a yellow square marks other aircraft flagged as interesting. The amber bearing line points from the centre to the selection. An arrow at the edge means the aircraft is beyond the displayed radius. Photos have a one-pixel border and stay up for ten seconds from first display. A pending lookup can keep details open for up to 45 seconds.

The current source builds show departure and arrival airport names when a callsign has a route match. Aircraft icons follow the reported ground track and use ground speed to estimate motion for up to 20 seconds after each update. The offline map marks airports and airfields with runway symbols. Airport names remain enabled at 40 and 50 km, with crowded labels omitted. Regenerate the map with `configure.py` to pick up these markers.

On current source builds, press the button four times quickly to toggle the analog clock. It stays open until you toggle it again or restart the device. The clock syncs over Wi-Fi and uses the `radar_timezone` substitution, which defaults to UTC in `download.yaml` and Europe/London in `radar-360.yaml`.

The web panel also has a **Clock face** switch under **Display**. Under **Aircraft**, use **Next aircraft**, **Previous aircraft**, or **Clear aircraft selection** to control the on-screen details.

## Credits

Based on [Scott Bambrick's RD03 work](https://github.com/scottbambrick/esphome-geekmagic-radar-360) under the included MIT licence. Flight data from [ADSB.fi](https://adsb.fi/). Map data © [OpenStreetMap contributors](https://www.openstreetmap.org/copyright). The optional offline map uses [OpenFreeMap](https://openfreemap.org/) and [OpenMapTiles](https://openmaptiles.org/).
