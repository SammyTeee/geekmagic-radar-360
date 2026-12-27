"""Package the offline map assets for a device with on-device Wi-Fi setup."""

import argparse
import json
from pathlib import Path

from PIL import Image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("assets", type=Path, help="Directory populated by build_map.py")
    args = parser.parse_args()
    home = json.loads((args.assets / ".esphome/home.json").read_text(encoding="utf-8-sig"))
    dest = Path(__file__).resolve().parents[1] / ".esphome/native-map-data.h"
    dest.parent.mkdir(exist_ok=True)
    parts = ["#pragma once", "namespace local_map_data {",
             f"constexpr double lat={float(home['lat'])}, lon={float(home['lon'])};",
             (args.assets / "map_places.h").read_text(encoding="utf-8")]
    for index, suffix in enumerate(("map", "5km", "10km", "25km", "50km")):
        with Image.open(args.assets / f"radar-{suffix}.png") as im:
            if im.size != (360, 360):
                parser.error(f"Invalid dimensions for {suffix}")
            if index == 0:
                gray = im.getchannel("B").point(lambda b: 255 - max(0, min(255, (b-23)*255//64)))
            else:
                gray = im.convert("L")
            if gray.getextrema()[0] == gray.getextrema()[1]:
                parser.error(f"Blank map layer for {suffix}")
            pixels = gray.tobytes()
            parts.append(f"constexpr unsigned char layer{index}[] = {{")
            for start in range(0, len(pixels), 128):
                parts.append(",".join(map(str, pixels[start:start+128])) + ",")
            parts.append("};")
    parts.append("}")
    dest.write_text("\n".join(parts), encoding="utf-8")


if __name__ == "__main__":
    main()
