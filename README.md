# geekmagic radar 360 firmware

esphome firmware for the geekmagic rd03, a 360 × 360 round flight radar.

[latest release, precompiled binaries and sha-256 checksums](https://github.com/SammyTeee/geekmagic-radar-360/releases/latest)

## features

- live, north-up flight radar with a street map, range rings, and an adjustable sweep and trail.
- 0.5–50 km map radius, defaulting to 25 km. aircraft selection has a separate 25 or 50 km range and lists up to 12 nearby aircraft.
- directional plane icons, helicopter icons, and coloured markers for uk police, military, and other aircraft flagged as interesting.
- amber airport runway markers with airport labels through 50 km. crowded labels are skipped to avoid overlap.
- aircraft details with callsign, type, distance, altitude, speed, departure, arrival, and a photo when available.
- new-aircraft fly-by animation. choose off, all aircraft, or highlighted aircraft only. alerts skip the first batch after startup or a zoom change and play at most once every 30 seconds.
- automatic light and dark maps at local sunrise and sunset, with manual day and night modes.
- analog clock, adjustable backlight, and a local web panel with no login.
- staggered 15–20 second feed polling and backoff on http 429 when multiple radars share a connection.
- optional source build with offline street maps and a connected computer's cpu, gpu, and memory stats.

## rear-button controls

| press | action |
| --- | --- |
| single tap | select the next aircraft |
| double tap | advance the map radius |
| four quick taps | toggle the analog clock |
| hold about one second | show or close the ip address screen |

## credits

based on [scott bambrick's rd03 work](https://github.com/scottbambrick/esphome-geekmagic-radar-360) under the included mit licence. flight data from [adsb.fi](https://adsb.fi/), routes from [adsbdb](https://www.adsbdb.com/), and aircraft photos from [airport-data](https://airport-data.com/api/doc/). map data © [openstreetmap contributors](https://www.openstreetmap.org/copyright), with airport coordinates from [ourairports](https://ourairports.com/data/). the optional offline map uses [openfreemap](https://openfreemap.org/) and [openmaptiles](https://openmaptiles.org/).

## installation and updates

### install from the stock firmware

1. confirm the device is a geekmagic rd03. there is no verified stock recovery image included.
2. download the `.ota.bin` from the [latest release](https://github.com/SammyTeee/geekmagic-radar-360/releases/latest) and verify it against the published sha-256 checksum. the `.factory.bin` is for wired flashing only.
3. connect to the same network as the radar and open its current ip address in a browser. select **local firmware update**, upload the `.ota.bin`, and leave power connected until it restarts.
4. join **rd03 setup**. if the setup page does not open, visit **http://192.168.4.1/**. choose your 2.4 ghz home network and enter its wi-fi password.
5. reconnect to your home network. open the ip address shown on the radar or **http://radar21en.local/**.
6. enter the radar's location as decimal latitude and longitude, such as `51.5074,-0.1278`. press return, then select **apply location and restart**.

### update an existing esphome installation

open the radar's web panel, select the new `.ota.bin` under **update**, and wait for the device to restart. existing installations can keep their saved location, wi-fi credentials, and settings.

### choose which zoom levels double-click visits

open **double-click zoom levels** in the radar web panel. all levels are enabled by default. turn off any levels you want to skip. the radar remembers these switches after a restart, and you can still pick any level from **radar radius**. if all levels are disabled, double-click leaves the radius where it is.

### weather face

triple-click the device button or toggle **Weather face** under **Display**. the dial shows temperature in °C, wind and gusts in mph, and an arrow on the compass rim showing where the wind comes from. weather data comes from [Open-Meteo](https://open-meteo.com/). the radar requests current conditions while the face is open, using the saved location rounded to two decimal places.

### build the optional offline firmware

on windows with python 3.11, git, and the standard arial fonts:

```powershell
git clone https://github.com/SammyTeee/geekmagic-radar-360.git
cd geekmagic-radar-360
py -3.11 -m venv .venv
.\.venv\Scripts\python.exe -m pip install -r requirements.txt
.\.venv\Scripts\python.exe configure.py
.\.venv\Scripts\python.exe -m esphome compile radar-360.yaml
```

`configure.py` asks for wi-fi details and the map centre. keep `secrets.yaml` and the resulting personal firmware private. the downloadable release is built from `download.yaml` and is configured on the device.

### build native map labels with on-device setup

after generating your local maps with `configure.py`, run:

```powershell
.\.venv\Scripts\python.exe tools/prepare_device_map.py .
.\.venv\Scripts\python.exe -m esphome compile device-map.yaml
```

this build uses the device's web setup and draws town names from font glyphs in both themes when the configured location is near the packaged map centre. it uses downloaded tiles outside that area. keep the generated map header and firmware private because they contain the map centre and surrounding map data.

## make it your own

the firmware source is yours to edit and rebuild. change the display, controls, data sources, or what the rd03 does entirely, within the hardware's limits. with the stock firmware, you're limited to its built-in settings. start with `download.yaml` for the release build or `radar-360.yaml` for the offline build.
