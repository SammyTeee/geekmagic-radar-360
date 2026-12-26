import argparse
import json
import math
import mapbox_vector_tile
from pathlib import Path

import requests
from PIL import Image, ImageOps, ImageDraw

root = Path(__file__).resolve().parent
parser = argparse.ArgumentParser()
parser.add_argument("--cached-markers", type=Path, metavar="TILE_CACHE",
                    help="Regenerate map_places.h from an existing tile cache without network access.")
args = parser.parse_args()
home = json.loads((root / ".esphome/home.json").read_text(encoding="utf-8-sig"))
lat, lon = home["lat"], home["lon"]
# OpenFreeMap serves OpenStreetMap data in the OpenMapTiles schema.
if args.cached_markers:
    cache = args.cached_markers
else:
    manifest = requests.get("https://tiles.openfreemap.org/planet", timeout=20)
    manifest.raise_for_status()
    template = manifest.json()["tiles"][0]
    cache = root / ".esphome/osm-vector" / template.split("/")[-4]
    cache.mkdir(parents=True, exist_ok=True)
places = {}
place_rank = {"city": 0, "town": 1, "village": 2, "suburb": 3, "hamlet": 4, "neighbourhood": 5}

def render_tile(zoom, x, y, centre_x, centre_y, km_per_tile):
    path = cache / f"{zoom}-{x}-{y}.pbf"
    if not path.exists():
        if args.cached_markers:
            raise FileNotFoundError(path)
        response = requests.get(template.format(z=zoom, x=x, y=y), timeout=25)
        response.raise_for_status()
        path.write_bytes(response.content)
    layers = mapbox_vector_tile.decode(path.read_bytes(), default_options={"y_coord_down": True})
    tile = Image.new("L", (512, 512), 245)
    draw = ImageDraw.Draw(tile)
    for layer_name in ("landcover", "water", "waterway", "transportation", "place", "aerodrome_label"):
        layer = layers.get(layer_name, {})
        extent = layer.get("extent", 4096)
        for feature in layer.get("features", []):
            geom = feature["geometry"]
            coords, kind = geom["coordinates"], geom["type"]
            props = feature["properties"]
            cls = props.get("class")
            if layer_name in ("place", "aerodrome_label"):
                airport = layer_name == "aerodrome_label"
                name = props.get("name:en") or props.get("name")
                if kind == "Point" and name and name.isascii() and (airport or cls in place_rank):
                    dx = (x+coords[0]/extent-centre_x)*km_per_tile
                    dy = (y+coords[1]/extent-centre_y)*km_per_tile
                    if math.hypot(dx, dy)<50:
                        places[(name, round(dx,1), round(dy,1))] = (-1 if airport else place_rank[cls], dx, dy, name)
                continue
            def points(line):
                return [(round(px*512/extent), round(py*512/extent)) for px,py in line]
            if kind in ("Polygon", "MultiPolygon") and layer_name in ("landcover", "water"):
                for polygon in (coords if kind=="MultiPolygon" else [coords]):
                    for i, ring in enumerate(polygon):
                        draw.polygon(points(ring), fill=(135 if layer_name=="water" else 219) if i==0 else 245)
            if kind in ("LineString", "MultiLineString"):
                major = cls in ("motorway","trunk","primary","secondary")
                for line in (coords if kind=="MultiLineString" else [coords]):
                    draw.line(points(line), fill=55 if major else 150, width=4 if major else 2)
    return tile, len(layers.get("transportation", {}).get("features", []))

def map_layer(radius_m, zoom):
    world = 2**zoom
    cx = (lon+180)/360*world
    cy = (1-math.asinh(math.tan(math.radians(lat)))/math.pi)/2*world
    km_per_tile = 40075.016686*math.cos(math.radians(lat))/world
    radius = radius_m/1000/km_per_tile
    left, top = math.floor(cx-radius), math.floor(cy-radius)
    right, bottom = math.floor(cx+radius), math.floor(cy+radius)
    mosaic = Image.new("L", ((right-left+1)*512,(bottom-top+1)*512))
    roads = 0
    for y in range(top,bottom+1):
        for x in range(left,right+1):
            tile, count = render_tile(zoom,x,y,cx,cy,km_per_tile)
            roads += count
            mosaic.paste(tile,((x-left)*512,(y-top)*512))
    box = tuple(v*512 for v in (cx-radius-left,cy-radius-top,cx+radius-left,cy+radius-top))
    print(f"{radius_m/1000:g} km: {roads} transport features", flush=True)
    return mosaic.resize((360,360), Image.Resampling.LANCZOS, box=box)

for km, zoom in [(5,12),(10,11),(25,10),(50,9)]:
    layer = map_layer(km*1000,zoom)
    if not args.cached_markers:
        layer.save(root / f"radar-{km}km.png")
gray = map_layer(5000/3,14)
lines = ["// OpenStreetMap contributors, via OpenFreeMap and OpenMapTiles.",
         "struct MapPlace { float x, y; const char *name; bool airport; };",
         "static constexpr MapPlace map_places[] = {"]
seen = set()
for rank, dx, dy, name in sorted(places.values(), key=lambda p: (p[0]>=0, math.hypot(p[1],p[2])>2,p[0],math.hypot(p[1],p[2]))):
    key = (name, round(dx), round(dy))
    if key not in seen:
        lines.append(f"  {{{dx:.4f}f, {dy:.4f}f, {json.dumps(name)}, {str(rank < 0).lower()}}},")
        seen.add(key)
lines.extend(["  {0, 0, nullptr, false}", "};"])
(root / "map_places.h").write_text("\n".join(lines)+"\n", encoding="utf-8")
if args.cached_markers:
    raise SystemExit
region = ImageOps.colorize(gray,black=(55,83,93),white=(9,26,32))
mask = Image.new("L",region.size)
ImageDraw.Draw(mask).ellipse((0,0,359,359),fill=255)
canvas=Image.new("RGB",region.size,(6,16,23))
canvas.paste(region,mask=mask)
canvas.save(root / "radar-map.png")
