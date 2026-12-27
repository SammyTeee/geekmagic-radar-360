"""Render a 25 km Day-mode label comparison from ESPHome's generated assets."""

import argparse
import math
from pathlib import Path
import re

from PIL import Image, ImageDraw


def asset(source, name):
    values = re.search(rf"\b{name}\[\] PROGMEM = \{{([^}}]+)\}}", source)[1]
    return bytes(int(value.strip(), 0) for value in values.split(",") if value.strip())


class Caption:
    def __init__(self, source, name):
        font, _, _, height, *metrics = re.search(
            rf"new\({name}\) font::Font\(([^)]+)\)", source
        )[1].split(", ")
        if metrics[-1] != "1":
            raise ValueError("The preview expects 1-bit caption glyphs.")
        self.height = int(height)
        entries = re.search(rf"\b{font}\[\] = \{{(.+?)\}};", source)[1]
        self.glyphs = {}
        for code, data, offset, advance, dx, dy, width, height in re.findall(
            r"\{(\d+), \((\w+) \+ (\d+)\), (\d+), (-?\d+), (-?\d+), (\d+), (\d+)\}",
            entries,
        ):
            self.glyphs[chr(int(code))] = (int(offset), int(advance), int(dx),
                                          int(dy), int(width), int(height))
        self.data = asset(source, data)

    def bounds(self, x, y, text, horizontal, vertical):
        cursor = 0
        left = None
        for char in text:
            _, advance, dx, *_ = self.glyphs.get(char, self.glyphs[" "])
            left = cursor + dx if left is None else min(left, cursor + dx)
            cursor += advance
        if horizontal == "center":
            x -= cursor // 2
        elif horizontal == "right":
            x -= cursor
        if vertical == "center":
            y -= self.height // 2
        elif vertical == "bottom":
            y -= self.height
        return x, y, cursor - (left or 0), self.height

    def draw(self, draw, x, y, text, color):
        for char in text:
            offset, advance, dx, dy, width, height = self.glyphs.get(char, self.glyphs[" "])
            for bit in range(width * height):
                if self.data[offset + bit // 8] & (128 >> (bit % 8)):
                    draw.point((x + dx + bit % width, y + dy + bit // width), fill=color)
            x += advance


def rounded(value):
    return int(math.copysign(math.floor(abs(value) + 0.5), value))


def rgb565(color):
    red, green, blue = color
    return tuple((value << shift) | (value >> (8 - 2 * shift))
                 for value, shift in zip((red >> 3, green >> 2, blue >> 3), (3, 2, 3)))


def render(source, places, map_pixels, old):
    caption = Caption(source, "day_caption")
    image = Image.new("RGB", (360, 360))
    colors = [rgb565((236 - d // 3, 243 - d // 4, 240 - d // 5)) for d in range(256)]
    image.putdata([colors[255 - alpha] for alpha in map_pixels])
    draw = ImageDraw.Draw(image)
    grid, airport, aircraft, sweep = map(rgb565, (
        (120, 149, 156), (139, 71, 0), (0, 105, 100), (15, 120, 63),
    ))
    ink = (0, 0, 0)
    for radius in (89, 177):
        draw.circle((180, 180), radius, outline=grid)
    draw.line((3, 180, 357, 180), fill=grid)
    draw.line((180, 3, 180, 357), fill=grid)
    used = []

    def place_label(x, y, name, horizontal, vertical):
        left, top, width, height = caption.bounds(x, y, name, horizontal, vertical)
        pad_x, pad_y = (2, 1) if old else (4, 2)
        box = l, t, r, b = left - pad_x, top - pad_y, left + width + pad_x, top + height + pad_y
        if max(abs(l - 180), abs(r - 180)) ** 2 + max(abs(t - 180), abs(b - 180)) ** 2 > 172 ** 2:
            return False
        if any(l <= br and bl <= r and t <= bb and bt <= b for bl, bt, br, bb in used):
            return False
        used.append(box)
        caption.draw(draw, left, top, name, ink)
        return True

    for dx, dy, name, is_airport in places:
        x = 180 + rounded(float(dx) * 180 / 25)
        y = 180 + rounded(float(dy) * 180 / 25)
        if (x - 180) ** 2 + (y - 180) ** 2 > 168 ** 2:
            continue
        is_airport = is_airport == "true"
        if is_airport:
            draw.rectangle((x - 2, y - 4, x + 2, y + 4), fill=airport)
            for offset in (-2, 0, 2):
                draw.point((x, y + offset), fill=rgb565((6, 16, 23)))
        if len(used) == (12 if old else 6):
            continue
        gap = 6 if is_airport else 3
        side = -1 if y > 260 else 1
        vertical, opposite = ("top", "bottom") if side > 0 else ("bottom", "top")
        if not place_label(x, y + gap * side, name, "center", vertical) and not old:
            place_label(x, y - gap * side, name, "center", opposite)

    draw.line((180, 180, 307, 57), fill=sweep)
    for x, y, call in ((117, 122, "BAW274"), (237, 182, "RYR8K"), (204, 239, "EZY24")):
        draw.polygon([(x, y - 7), (x - 1, y + 5), (x + 1, y + 5)], fill=aircraft)
        draw.polygon([(x, y - 3), (x - 7, y + 2), (x + 7, y + 2)], fill=aircraft)
        draw.polygon([(x, y + 3), (x - 3, y + 6), (x + 3, y + 6)], fill=aircraft)
        side = -1 if x > 228 else 1
        horizontal, opposite = ("left", "right") if side > 0 else ("right", "left")
        if old:
            left, top, _, _ = caption.bounds(x + 13 * side, y, call, horizontal, "center")
            caption.draw(draw, left, top, call, ink)
        else:
            for px, py, h, v in (
                (x + 13 * side, y, horizontal, "center"),
                (x - 13 * side, y, opposite, "center"),
                (x, y - 12, "center", "bottom"),
                (x, y + 12, "center", "top"),
                (x + 13 * side, y - 16, horizontal, "center"),
                (x - 13 * side, y - 16, opposite, "center"),
                (x + 13 * side, y + 16, horizontal, "center"),
                (x - 13 * side, y + 16, opposite, "center"),
            ):
                if place_label(px, py, call, h, v):
                    break
    draw.circle((180, 180), 3, fill=ink)
    mask = Image.new("L", image.size)
    ImageDraw.Draw(mask).ellipse((0, 0, 359, 359), fill=255)
    image.putalpha(mask)
    return image


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("generated_cpp", type=Path, help="ESPHome-generated src/main.cpp")
    parser.add_argument("places", type=Path, help="A generated map_places.h")
    parser.add_argument("output", type=Path, help="Path to the output PNG")
    parser.add_argument("--map", type=Path, help="Use a local 360 × 360 radar-25km.png")
    parser.add_argument("--native", action="store_true", help="Render one 360 × 360 frame")
    args = parser.parse_args()
    source = args.generated_cpp.read_text(encoding="utf-8")
    places = re.findall(
        r'\{\s*(-?[\d.]+)f,\s*(-?[\d.]+)f,\s*"([^"]+)",\s*(true|false)\s*\}',
        args.places.read_text(encoding="utf-8"),
    )
    if args.map:
        with Image.open(args.map) as map_image:
            if map_image.size != (360, 360):
                parser.error("--map must be a 360 × 360 image")
            map_pixels = map_image.convert("L").tobytes()
    else:
        map_data = re.search(r"new\(map_25km\) image::Image\((\w+),", source)[1]
        map_pixels = asset(source, map_data)
        if min(map_pixels) == max(map_pixels):
            parser.error("The firmware contains a blank 25 km map. Supply a generated map with --map.")
    if args.native:
        render(source, places, map_pixels, old=False).save(args.output)
        return
    comparison = Image.new("RGB", (768, 410), "#202a30")
    draw = ImageDraw.Draw(comparison)
    for x, old, title in ((16, True, "Before"), (392, False, "After")):
        draw.text((x + 180, 22), title, fill="white", anchor="mm", font_size=18)
        frame = render(source, places, map_pixels, old)
        comparison.paste(frame, (x, 38), frame)
    comparison.save(args.output)


if __name__ == "__main__":
    main()
