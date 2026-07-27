# fractal flower — CUDA renderer

The interactive HTML version is the *design tool*. This is the *render engine*:
same fractals, same scene function, same colour, running on the GPU with no
browser in the way. Explore in the GUI, hit **COPY CONFIG**, paste it into a
`.json`, render it here at whatever resolution you can afford.

## Build

Requires the CUDA Toolkit. Blackwell GPUS need **CUDA 12.8 or newer**. 

Linux / WSL:

    cd cuda
    make                # still renderer
    make preview        # + interactive window (needs libglfw3-dev)

Windows (x64 Native Tools Command Prompt):

    cd cuda
    build.bat
    build.bat preview   # set GLFW_DIR first

Different card: `make ARCH=89` (40-series), `86` (30-series), `75` (20-series),
or `make portable` for a fat binary covering all of them.

    ./flower --devices        # confirm the card is seen

## Render

    ./flower --preset ember --out bloom.png -w 3840 -h 2160 --ss 2

    ./flower --config mine.json --out huge.png \
             -w 7680 -h 4320 --ss 3 --steps 320

    ./flower --config mine.json --preview

    ./flower --config mine.json --frames 180 --outdir turn/ -w 1920 -h 1080

Override anything without editing the file:

    ./flower --preset twilight --set surface=2 --set tau=0.62 --set petalCount=11

### Options

| flag | meaning |
| --- | --- |
| `--config f.json` | flat config from the GUI's COPY CONFIG |
| `--preset name` | `botanic`, `twilight`, `ember`, `machine` |
| `--set k=v` | override one key, repeatable |
| `-w`, `-h` | output pixels |
| `--ss n` | supersample per axis; `2` = 4 samples/px, `3` = 9 |
| `--steps n` | max march steps — raise for deep lacework |
| `--tile px` | tile edge, default 128 |
| `--theta`, `--phi`, `--zoom` | orbit azimuth / elevation (rad), framing |
| `--panx/--pany/--panz` | shift the look-at point |
| `--frames n`, `--outdir d` | turntable sequence |

### Preview window

`make preview` gives you the full control panel from the HTML tool, drawn over
the live GPU render — surface mode, per-part fractal choice, bloom geometry,
colour schemas, lighting, presets, MUTATE.

    ./flower --preview
    ./flower --config mine.json --preview -w 7680 -h 4320 --ss 3

Drag to orbit, middle- or right-drag to pan (shift+left-drag also pans), scroll to zoom, `F` resets the view. Click a row to cycle it forward, right-click to
cycle back, drag a slider track to set it. `TAB` hides the panel, `M` cycles
surface mode, `R` mutates, `Q` quits.

**SAVE PNG** renders the full `-w/-h/--ss` still to `--out` (the window freezes
while it works — progress prints to the terminal). **SAVE CONFIG JSON** writes
`flower_config.json`, which you can feed back to `--config` or into the browser
tool.

## Surface modes

`surface` in the config, same integers as the GUI:

| value | mode | what you see |
| --- | --- | --- |
| `3` | **LEVEL SET** (default) | an escape-count contour of the set — `tau` slides it from solid to lacework |
| `1` | **BOUNDARY** | the set's own edge, envelope clips only |
| `2` | **PURE** | raw fractal in a sphere, symmetry from the polar fold; no stem/leaves/core |
| `0` | **DEFORM** | botanical envelope displaced by the fractal field |

`tau` only matters in LEVEL SET. Low `tau` = solid and heavy; high = open and
filigreed. `0.35` reads as a solid stem with lacy petals.

## Notes on cost

Cost scales with `width × height × ss² × steps × iterations`. An 8K frame at
`--ss 3 --steps 320` with Mandelbulb petals at 8 iterations is minutes, not
seconds — it is doing tens of billions of fractal evaluations. If the display
driver resets mid-render, lower `--tile` (each launch gets shorter) or render
from a machine where the card isn't driving a monitor.

`--use_fast_math` is on by default in the Makefile. It changes nothing visible
but is a large speedup; drop it if you want bit-exact parity with the CPU
version.

## Files

    src/flower.cuh   scene: fractal DEs, surface modes, shading  (device)
    src/render.cu    kernel, tiling, multi-GPU banding
    src/config.hpp   colour schemas, presets, flat-JSON load/save (host)
    src/png.hpp      dependency-free PNG writer
    src/gui.hpp      immediate-mode control panel over legacy GL
    src/font6x8.hpp  bitmap font for the panel
    src/preview.hpp  interactive window: live render + panel
    src/main.cu      CLI, turntable

PNGs are written with uncompressed deflate so there is nothing to link against
— valid, lossless, just larger than they need to be. Run `optipng` on them if
that matters.
