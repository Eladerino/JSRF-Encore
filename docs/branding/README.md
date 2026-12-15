# Branding

JSRF Encore's own art, drawn as SVG for this fork in the Remade HUD's
language: the dk_hudkit palette, leaning cut-corner shapes with an ink
keyline, a sprayed band with drips, and the HUD's spray can. The record
and the snapped chain are drawn here too. Nothing is taken from the game.

- `jsrf-encore-icon.svg`: the `.nro` icon. The build uses
  `port/switch/icon.jpg`, a 256x256 baseline JPEG rendered from it,
  because the homebrew menu reads only that format.
- `jsrf-encore-banner.svg` / `.png`: the header on the front page and on
  release posts. The title and tagline are set in Inter Black Italic and
  Inter (OFL). Pages should use the PNG, because the SVG falls back to
  another font where Inter is not installed. The banner sits on its own
  dark card, so it reads the same on light and dark pages.

To render both again (needs cairosvg, Pillow and the Inter fonts):

```
python3 -c "import io,cairosvg;from PIL import Image;b=cairosvg.svg2png(url='docs/branding/jsrf-encore-icon.svg',output_width=1024,output_height=1024);Image.open(io.BytesIO(b)).convert('RGB').resize((256,256),Image.LANCZOS).save('port/switch/icon.jpg',quality=95,progressive=False,subsampling=0)"
python3 -c "import cairosvg;cairosvg.svg2png(url='docs/branding/jsrf-encore-banner.svg',write_to='docs/branding/jsrf-encore-banner.png',output_width=1600,output_height=440)"
```

Inside the game's own menu the title is drawn in the game's lettering,
which is read from the player's files at run time.
