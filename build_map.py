import io
import json
import math
from pathlib import Path

import requests
from PIL import Image, ImageOps, ImageDraw

root = Path(__file__).resolve().parent
home = json.loads((root / ".esphome/home.json").read_text(encoding="utf-8-sig"))
lat, lon = home["lat"], home["lon"]
def map_layer(radius_m, zoom):
    world = 256 * 2**zoom
    cx = (lon+180)/360*world
    cy = (1-math.asinh(math.tan(math.radians(lat)))/math.pi)/2*world
    radius = radius_m*world/(40075016.686*math.cos(math.radians(lat)))
    left, top = math.floor((cx-radius)/256), math.floor((cy-radius)/256)
    right, bottom = math.floor((cx+radius)/256), math.floor((cy+radius)/256)
    cache = root / ".esphome/osm"
    cache.mkdir(exist_ok=True)
    mosaic = Image.new("RGB", ((right-left+1)*256,(bottom-top+1)*256))
    for y in range(top,bottom+1):
        for x in range(left,right+1):
            path = cache / f"{zoom}-{x}-{y}.png"
            if not path.exists():
                response = requests.get(f"https://tile.openstreetmap.org/{zoom}/{x}/{y}.png",
                    headers={"User-Agent":"SamRadar360/1.0 (personal desktop flight display)"},timeout=20)
                response.raise_for_status()
                Image.open(io.BytesIO(response.content)).verify()
                path.write_bytes(response.content)
            mosaic.paste(Image.open(path),((x-left)*256,(y-top)*256))
    box = (cx-radius-left*256,cy-radius-top*256,cx+radius-left*256,cy+radius-top*256)
    region = mosaic.resize((360,360),Image.Resampling.LANCZOS,box=box)
    # Keep the roads and settlements legible behind bright aircraft symbols.
    gray = ImageOps.autocontrast(ImageOps.grayscale(region),cutoff=1)
    return gray


for km, zoom in [(5, 11), (10, 10), (25, 9), (50, 8)]:
    map_layer(km*1000, zoom).save(root / f"radar-{km}km.png")
gray = map_layer(5000/3, 13)
region = ImageOps.colorize(gray,black=(55,83,93),white=(9,26,32))
mask = Image.new("L",region.size)
ImageDraw.Draw(mask).ellipse((0,0,359,359),fill=255)
canvas=Image.new("RGB",region.size,(6,16,23))
canvas.paste(region,mask=mask)
canvas.save(root / "radar-map.png")
