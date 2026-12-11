# Button Designer

A native macOS app (Qt 6 / C++) for designing animated **buttons, toggles, knobs, faders,
sliders and level meters**, and exporting them as PNG sprite sheets, with loader code for audio
plug-ins, web pages and games.

![Button Designer main window](docs/screenshots/main.png)

## Features

**Designer**
- Live preview of the normal and pressed states (or off and on), on a checkerboard, a colour or
  a custom background, at 100–400 % zoom.
- Text and icons: any font, multi-line labels, text outline and shadow, and the Lucide icon set
  or your own SVG.
- Fills: solid, horizontal/vertical/radial/angled gradients with an optional middle colour, or
  an **image fill** (stretch, cover, contain, scale, offset).
- Shapes: rectangle, rounded, pill, ellipse, quick shapes, and **custom SVG path** shapes (typed
  path data or the outline of an .svg file).
- Border, two drop shadows, inner emboss, pressed state, move/rotate/scale.
- **Gloss** (highlight, band, glass, bevel highlight, bottom glow), **shine** (streak, band or
  spot, which can sweep across in an animation) and a fading **reflection**.
- **LED light** for buttons and toggles: inside left/right or above/below, with on/off colours,
  a notch and an adjustable glow.
- Collapsible option sections with on/off switches, and "Show Only Active" to keep the panels
  short. Number fields take typed values as well as the arrows.

**Animation and keyframes**
- Start and End styles blended over up to 256 frames, with easing and ping-pong loops.
- A **filmstrip** of every frame along the bottom of the window. Click a frame to edit it, and it
  becomes a keyframe. Keyframes can blend or hold, and the right-click menu has copy, paste and
  duplicate.
- Every frame is centred on the control's body, so frames line up.

![Filmstrip and keyframes](docs/screenshots/keys.png)

**Knobs, faders, sliders and meters**
- Drawn knobs whose whole body turns with the value while the lighting and label stay still,
  with pointer styles and grip ridges.
- Ticks with **individual tick colours**, ticks that **light up with the value** (with an off
  colour and glow), and a value arc filled with a solid colour, a gradient, low/mid/high zones,
  or colours matching the ticks.
- Faders and sliders with track ticks, and segmented meters with zones.
- Value curves (linear, skew, log) for the frame-to-value mapping.

![Knob with zone-coloured arc and lit ticks](docs/screenshots/knob.png)

**My Art**
- Use your own PNG or layered SVG for button and toggle states, knob bodies and pointers,
  fader caps and meters.
- Apply the Style tab's shadow, gloss, shine, reflection and label to your art.
- **Extract** a frame from a sprite sheet with rectangle/ellipse regions, smart selection by
  colour or whole object, and a magnetic-edge lasso, with edge clean-up.
- **Use as Shape** traces an image's outline into a smooth custom shape (button, toggle, knob
  body, fader cap, slider cap or meter housing), so every style option works on it.
- Tools: a filmstrip importer (re-slice and resample an existing strip) and a two-image tween.

![My Art](docs/screenshots/art.png)

![Extract from a sprite sheet](docs/screenshots/extract.png)

**Export**
- Horizontal, vertical or grid sheets at @1x–@4x, with a gap between frames and optional frame
  data JSON.
- Batch export: one sheet per label.
- `skin.json` describing every control (frame sizes, cells, named states, files for each scale),
  plus loader code for **JUCE**, **iPlug2**, **HISE**, **CSS/HTML** and **React**.

![Export options](docs/screenshots/export.png)

## Sample output

A knob strip (the first 12 of 64 frames):

![Knob sprite strip](docs/screenshots/knob-strip.png)

An animated button with a sweeping shine and a colour keyframe (the first 6 of 24 frames):

![Button sprite strip](docs/screenshots/button-strip.png)

![Sample buttons](samples/step1-samples.png)

## Build on macOS

Requires the Xcode command line tools, [Homebrew](https://brew.sh), Qt 6 and CMake.

```bash
xcode-select --install
```

```bash
brew install qt cmake
```

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$(brew --prefix qt)"
```

```bash
cmake --build build -j
```

```bash
open build/ButtonDesigner.app
```

### Standalone app

`scripts/make-app.sh` builds `dist/Button Designer.app` with Qt bundled (via `macdeployqt`), so
it runs on a Mac without Homebrew. Add `--dmg` to also make a disk image.

```bash
scripts/make-app.sh
```

### Tests

```bash
build/bd-tests
```

## Command-line renderer

`bd-render` renders a saved design (`.json` preset) without opening the app:

```bash
build/bd-render presets/glossy-blue.json /tmp/glossy --scales 1,2
```

```bash
build/bd-render presets/glossy-blue.json /tmp/skin --batch "Play;Options;Quit" --layout vertical --scales 1,2 --skin
```

## skin.json and loader code

Tick "Write skin.json" when exporting. Each export adds its controls to `skin.json` in the
output folder (an existing control with the same id is replaced) and writes loader code to
`loaders/`:

| Target | File | What it gives you |
| --- | --- | --- |
| JUCE | `juce/ButtonDesignerSkin.h` | `FilmstripSlider`, `SpriteButton`, `SpriteMeter` and a factory per control |
| iPlug2 | `iplug2/ButtonDesignerSkin_iPlug2.txt` | `LoadBitmap` and control lines for `mLayoutFunc` |
| HISE | `hise/ButtonDesignerSkin.js` | HiseScript for onInit: filmstrip knobs and buttons, panel meters |
| CSS/HTML | `css/skin.css`, `skin.js`, `demo.html` | open `demo.html` to try every control in a browser |
| React | `react/ButtonDesignerSkin.jsx` | `SpriteButton`, `SpriteToggle`, `SpriteKnob`, `SpriteMeter` |

iPlug2 and HISE need single-strip sheets: use the vertical layout (HISE) or a horizontal or
vertical strip (iPlug2), and leave out pressed copies of animated frames.

## Project layout

| Path | Contents |
| --- | --- |
| `src/core/` | Rendering engine (no UI): styles, renderer, effects, designs and keyframes, controls, art, tracing and selection, sprite sheets, skin and loaders |
| `src/app/` | The designer window, panels, preview, filmstrip and dialogs |
| `tools/bd_render.cpp` | Command-line renderer |
| `tests/core_tests.cpp` | Core tests |
| `scripts/make-app.sh` | Standalone .app and .dmg builder |
| `presets/` | Sample designs |
| `resources/icons/` | Lucide icons |

## Credits

Icons are from [Lucide](https://lucide.dev), used under the ISC licence (see
`resources/icons/lucide/LICENSE.txt`).

## Licence

Button Designer is free software under the GNU General Public License v3.0 (see `LICENSE`).
Copyright (C) 2026 InterState-666.

The Lucide icons keep their own ISC licence (`resources/icons/lucide/LICENSE.txt`). The app is
built with Qt, used under the GNU LGPL v3.
