# Branding

JSRF Encore's own art: drawn as SVG for this fork, in the Remade HUD
palette, with nothing taken from the game.

- `jsrf-encore-icon.svg`: the `.nro` icon. The build uses
  `port/switch/icon.jpg`, a 256x256 baseline JPEG rendered from it,
  because the homebrew menu reads only that format.
- `jsrf-encore-wordmark.svg` / `.png`: the title on this page and on
  release posts, set in Inter Black Italic (OFL).

To render the icon again (needs cairosvg and Pillow):

```
python3 -c "import io,cairosvg;from PIL import Image;b=cairosvg.svg2png(url='docs/branding/jsrf-encore-icon.svg',output_width=1024,output_height=1024);Image.open(io.BytesIO(b)).convert('RGB').resize((256,256),Image.LANCZOS).save('port/switch/icon.jpg',quality=95,progressive=False,subsampling=0)"
```

Inside the game's own menu the title is drawn in the game's
lettering, which is read from the player's files at run time.
