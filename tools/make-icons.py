#!/usr/bin/env python3
"""The app's icons from Lichess's own, unchanged (tools/logo, lila's public/logo/lichess-favicon-512.png) -> assets/*.png. Needs Pillow.
Lichess's licence for it: "Only use to refer to lichess.org". The drawing takes up 68 % of the canvas, as with every other app."""
import os
from PIL import Image
HERE = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
pic = Image.open(os.path.join(HERE, "tools", "logo", "lichess-favicon-512.png")).convert("RGBA")
pic = pic.crop(pic.getchannel("A").getbbox())
for name, (canvas, size) in {"app_pane": (84, 56), "icon": (84, 56), "mini": (80, 54), "tile_icon": (176, 120)}.items():
    k = size / max(pic.size); small = pic.resize((round(pic.width * k), round(pic.height * k)), Image.LANCZOS)
    im = Image.new("RGBA", (canvas, canvas), (0, 0, 0, 0)); im.alpha_composite(small, ((canvas - small.width) // 2, (canvas - small.height) // 2))
    im.save(os.path.join(HERE, "assets", name + ".png")); print(name, im.size, "drawing", im.getchannel("A").getbbox())
