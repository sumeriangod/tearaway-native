# Xbox Series X controller illustration

`xbox-series-x-black.svg` is unmodified from the Gamepad Asset Pack:

- Source: https://github.com/AL2009man/Gamepad-Asset-Pack
- File: `Controller Asset Pack/Xbox Wireless Controller Images/Default Theme/Theme SVG/Xbox Series X Color/Xbox Series X Controller VSCView Black.svg`
- Author: Al. Lopez
- License: MIT, Copyright (c) 2024 Al. Lopez. See `LICENSE-Gamepad-Asset-Pack.txt`.

`xbox-series-x-black-outline.svg` is the adapted source for the controller
illustration. It gives the body a dark fill, the outlines a light fill and drops the author's
local export paths. `xbox-series-x-black-outline.png` is the 1024x512 reference image.

The upstream README notes that parts of the pack are based on official controller graphics. The
SVG is used here under the repository's MIT terms.

Rasterizer: `tools/prompts/svg_raster.c` (nanosvg, zlib licence).

Reproduce the reference PNG with:

    cc -O2 -Ilauncher/third_party/nanosvg tools/prompts/svg_raster.c -o tools/prompts/svg_raster -lm
    py -3.13 tools/prompts/build_controller_svg.py
    py -3.13 tools/prompts/render_controller_svg.py --rasterizer tools/prompts/svg_raster

# Xbox Series controller line art

`xbox-series-lineart.svg` and `xbox-series-lineart.png` are from the Gamepad Line Art Pack:

- Source: https://gidedin.itch.io/gamepad-line-art-pack
- File: `svg/regular/xbox-series.svg` and `png/regular/light/xbox-series.png`
- Author: gidedin
- License: CC0 1.0 Universal. See `LICENSE-Gamepad-Line-Art-Pack.txt`.
- The pack covers the drawings only and grants no trademark rights. The controller art is not
  presented as endorsed by Microsoft.
