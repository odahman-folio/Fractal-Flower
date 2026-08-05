# fractal flower — CUDA renderer

<img width="1920" height="1080" alt="flower" src="https://github.com/user-attachments/assets/157a84da-8200-41b6-9f92-3a1cb7e212b6" />
<img width="1920" height="1080" alt="flower2" src="https://github.com/user-attachments/assets/fb2c14a5-4653-4f1c-9882-429a79bb411d" />
_________________________________________________________________________________________________________________________________________________________


https://github.com/user-attachments/assets/cddb14fe-7e49-48a7-91a0-c77be8020b08



## Build

Raw CUDA ray marcher that grows botanical forms out of 3D fractals — no image libraries, no GUI framework, no dependencies at all. Its own PNG encoder, its own immediate-mode control panel, tiled kernel launches with multi-GPU banding across mismatched cards. Peak throughput around 24.9 billion fractal evaluations in under 2 seconds on a single RTX 5060; 8K stills by supersampled tiles.

MIT · CUDA 12.8+ · Linux / Windows / WSL2

Architecture

Everything links against nothing but the CUDA runtime — plus GLFW, only if you build the preview window.

src/png.hpp — dependency-free PNG writer: chunks, CRC32, deflate by hand.
src/render.cu — kernel, tile scheduler, multi-GPU banding; a Blackwell card and two Pascal cards can share one render.
src/gui.hpp + src/font6x8.hpp — immediate-mode control panel drawn over legacy GL, bitmap font included.
src/flower.cuh — the scene: fractal distance estimators, surface modes, shading (device side).
src/config.hpp — colour schemas, presets, flat-JSON load/save (host).
src/preview.hpp — interactive window: live render + panel.
src/main.cu — CLI, turntable sequences.

PNGs are written with uncompressed deflate so there is nothing to link against — valid, lossless, just larger than they need to be. Run optipng on them if that matters.

Performance

Cost scales with width × height × ss² × steps × iterations. A preview-scale frame is interactive; an 8K frame at --ss 3 --steps 320 with Mandelbulb petals at 8 iterations sits at the far end of that curve — minutes, not seconds, tens of billions of evaluations per still.

If the display driver resets mid-render, lower --tile (each launch gets shorter) or render from a machine where the card isn't driving a monitor.

--use_fast_math is on by default in the Makefile. It changes nothing visible but is a large speedup; drop it if you want strict IEEE behaviour.

Build

Requires the CUDA Toolkit. Blackwell GPUs need CUDA 12.8 or newer.

Linux / WSL:

make                # still renderer
make preview        # + interactive window (needs libglfw3-dev)

Windows (x64 Native Tools Command Prompt):

build.bat
build.bat preview   # set GLFW_DIR first

Different card: make ARCH=89 (40-series), 86 (30-series), 75 (20-series), or make portable for a fat binary covering all of them.

./flower --devices        # confirm the card is seen
Render
./flower --preset ember --out bloom.png -w 3840 -h 2160 --ss 2

./flower --config mine.json --out huge.png \
         -w 7680 -h 4320 --ss 3 --steps 320

./flower --config mine.json --preview

./flower --config mine.json --frames 180 --outdir turn/ -w 1920 -h 1080

Override anything without editing the file:

./flower --preset twilight --set surface=2 --set tau=0.62 --set petalCount=11
Options
flag	meaning
--config f.json	flat config from SAVE CONFIG / COPY CONFIG
--preset name	botanic, twilight, ember, machine
--set k=v	override one key, repeatable
-w, -h	output pixels
--ss n	supersample per axis; 2 = 4 samples/px, 3 = 9
--steps n	max march steps — raise for deep lacework
--tile px	tile edge, default 128
--theta, --phi, --zoom	orbit azimuth / elevation (rad), framing
--panx/--pany/--panz	shift the look-at point
--frames n, --outdir d	turntable sequence
Preview window

make preview gives you a full control panel drawn over the live GPU render — surface mode, per-part fractal choice, bloom geometry, colour schemas, lighting, presets, MUTATE.

./flower --preview
./flower --config mine.json --preview -w 7680 -h 4320 --ss 3

Drag to orbit, middle- or right-drag to pan (shift+left-drag also pans), scroll to zoom, F resets the view. Click a row to cycle it forward, right-click to cycle back, drag a slider track to set it. TAB hides the panel, M cycles surface mode, R mutates, Q quits.

SAVE PNG renders the full -w/-h/--ss still to --out (the window freezes while it works — progress prints to the terminal). SAVE CONFIG JSON writes flower_config.json, which you can feed back to --config.

Surface modes

surface in the config, same integers as the GUI:

value	mode	what you see
3	LEVEL SET (default)	an escape-count contour of the set — tau slides it from solid to lacework
1	BOUNDARY	the set's own edge, envelope clips only
2	PURE	raw fractal in a sphere, symmetry from the polar fold; no stem/leaves/core
0	DEFORM	botanical envelope displaced by the fractal field

tau only matters in LEVEL SET. Low tau = solid and heavy; high = open and filigreed. 0.35 reads as a solid stem with lacy petals.

Configs & reproducibility

presets/ holds the built-in looks. SAVE CONFIG JSON in the preview window captures the current scene; feed it back with --config, or override single keys with --set. Camera framing (--theta, --phi, --zoom, pan) lives on the CLI.

Planned: camera state folded into the config schema, and every rendered PNG embedding its own config as a tEXt chunk — with --from-image to read it back, so each still becomes its own preset.
