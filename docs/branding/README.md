# Branding

JSRF Encore's own art, drawn as SVG for this fork in the Remade HUD's
language: the dk_hudkit palette, leaning cut-corner shapes with an ink
keyline, a sprayed band with drips, and the HUD's black label strip with
its three bars. The mark is a Side B cassette: a yellow label with a JSRF
strip and Encore lettered across it, cyan reel hubs, a sprayed yellow and
cyan band behind it, and a halftone ground. The yellow is the same one the
in-game menu title uses for "ENCORE". Nothing is taken from the game.

- `jsrf-encore-icon.svg`: the `.nro` icon. The build uses
  `port/switch/icon.jpg`, a 256x256 baseline JPEG rendered from it,
  because the homebrew menu reads only that format.
- `jsrf-encore-banner.svg` / `.png`: the header on the front page and on
  release posts. It sits on its own dark card, so it reads the same on
  light and dark pages.
- `tools/make_branding.py`: writes both SVGs. "Encore" is lettered in
  Sedgwick Ave Display and the rest in Inter Black Italic and Inter
  Medium (all OFL). The lettering is stored as outlines, so the SVGs need
  no fonts installed and no font file ships with the port. The Sedgwick
  Ave Display licence is in `LICENSES/OFL-SedgwickAveDisplay.txt`.

To write the SVGs again (needs fontTools and skia-pathops, plus the three
font files):

```
python3 docs/branding/tools/make_branding.py <font-dir> <out-dir>
```

To render the icon and banner from the SVGs (needs cairosvg and Pillow):

```
python3 -c "import io,cairosvg;from PIL import Image;b=cairosvg.svg2png(url='docs/branding/jsrf-encore-icon.svg',output_width=1024,output_height=1024);Image.open(io.BytesIO(b)).convert('RGB').resize((256,256),Image.LANCZOS).save('port/switch/icon.jpg',quality=95,progressive=False,subsampling=0)"
python3 -c "import cairosvg;cairosvg.svg2png(url='docs/branding/jsrf-encore-banner.svg',write_to='docs/branding/jsrf-encore-banner.png',output_width=1600,output_height=440)"
```

Inside the game's own menu the title is drawn in the game's lettering,
which is read from the player's files at run time.
