"""Configure a personal RD03 map and generate credentials once."""
import base64
from getpass import getpass
import json
from pathlib import Path
import secrets
import subprocess
import sys

import yaml

root = Path(__file__).resolve().parent
config = root / "secrets.yaml"
values = yaml.safe_load(config.read_text(encoding="utf-8")) if config.exists() else {}
if not values:
    ssid = input("2.4 GHz Wi-Fi name: ")
    password = getpass("Wi-Fi password: ")
    if not ssid or not 8 <= len(password) <= 63:
        sys.exit("Enter a network name and an 8 to 63 character Wi-Fi password.")
    values = dict(wifi_ssid=ssid, wifi_password=password,
                  api_key=base64.b64encode(secrets.token_bytes(32)).decode(),
                  web_password=secrets.token_urlsafe(16), ota_password=secrets.token_urlsafe(24))

lat = float(input("Map latitude (decimal degrees): "))
lon = float(input("Map longitude (negative west of Greenwich): "))
if not (-85 < lat < 85 and -179.8 < lon < 179.8):
    sys.exit("Location outside supported map bounds.")
values["flight_url"] = f'"https://opendata.adsb.fi/api/v3/lat/{lat}/lon/{lon}/dist/15"'
home = root / ".esphome/home.json"
home.parent.mkdir(exist_ok=True)
home.write_text(json.dumps({"lat": lat, "lon": lon}), encoding="utf-8")
subprocess.run([sys.executable, str(root / "build_map.py")], check=True)
config.write_text(yaml.safe_dump(values), encoding="utf-8")
print("Map ready. Keep secrets.yaml private and backed up.")
