// ============================================================================
// main.cu — CLI front end.
//
//   flower --preset ember --out bloom.png -w 3840 -h 2160 --ss 2
//   flower --config mine.json --out still.png -w 7680 -h 4320 --ss 3 --steps 320
//   flower --config mine.json --preview                (real-time orbit window)
//   flower --config mine.json --frames 180 --outdir turn/   (turntable)
//
// Configs come straight from the interactive GUI's "COPY CONFIG" button: paste
// the clipboard into a .json file and pass it with --config.
// ============================================================================
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <string>
#include <vector>
#include <chrono>
#include <ctime>
#include "config.hpp"
#include "render.h"
#include "png.hpp"

static float dclampfHost(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }

static void usage() {
    printf(
      "fractal flower — CUDA ray marcher\n\n"
      "  --config <file.json>   config from the GUI's COPY CONFIG button\n"
      "  --preset <name>        botanic | twilight | ember | machine\n"
      "  --set k=v              override any single config key (repeatable)\n"
      "  --out <file.png>       output image (default flower.png)\n"
      "  -w, --width <px>       default 1920\n"
      "  -h, --height <px>      default 1080\n"
      "  --ss <n>               supersample factor per axis, 1-4 (default 2)\n"
      "  --steps <n>            max march steps (default 260)\n"
      "  --tile <px>            tile edge, lower if the display driver resets\n"
      "  --theta <rad>          orbit azimuth (default 0.9)\n"
      "  --phi <rad>            orbit elevation (default 0.12)\n"
      "  --zoom <f>             1.0 = GUI framing\n"
      "  --panx/--pany/--panz   shift the look-at point\n"
      "  --frames <n>           render a full turntable of n frames\n"
      "  --outdir <dir>         where turntable frames go (must exist)\n"
      "  --preview              interactive window (build with make preview)\n"
      "  --devices              list CUDA devices and exit\n"
      "  --list-presets         show preset and schema names\n");
}

struct Args {
    std::string config, out = "flower.png", outdir = ".", preset;
    int width = 1920, height = 1080, ss = 2, steps = 260, tile = 128;
    float theta = 0.9f, phi = 0.12f, zoom = 1.0f;
    float panX = 0.0f, panY = 0.0f, panZ = 0.0f;
    int frames = 0;
    bool preview = false;
    std::vector<std::pair<std::string, double>> sets;
};

#include "preview.hpp"   // needs Args + dclampfHost; no-op without WITH_GLFW

int main(int argc, char** argv) {
    srand((unsigned)time(nullptr));
    Args A;
    for (int i = 1; i < argc; i++) {
        std::string a = argv[i];
        auto next = [&]() -> const char* { return (i + 1 < argc) ? argv[++i] : ""; };
        if (a == "--help" || a == "-?") { usage(); return 0; }
        else if (a == "--devices") { printf("CUDA devices:\n"); printDevices(); return 0; }
        else if (a == "--list-presets") {
            printf("presets: botanic twilight ember machine\nschemas:");
            for (int s = 0; s < NUM_SCHEMAS; s++) printf(" %s", SCHEMAS[s].id);
            printf("\n"); return 0;
        }
        else if (a == "--config")  A.config = next();
        else if (a == "--preset")  A.preset = next();
        else if (a == "--out")     A.out = next();
        else if (a == "--outdir")  A.outdir = next();
        else if (a == "-w" || a == "--width")  A.width = atoi(next());
        else if (a == "-h" || a == "--height") A.height = atoi(next());
        else if (a == "--ss")      A.ss = atoi(next());
        else if (a == "--steps")   A.steps = atoi(next());
        else if (a == "--tile")    A.tile = atoi(next());
        else if (a == "--theta")   A.theta = (float)atof(next());
        else if (a == "--phi")     A.phi = (float)atof(next());
        else if (a == "--zoom")    A.zoom = (float)atof(next());
        else if (a == "--panx")    A.panX = (float)atof(next());
        else if (a == "--pany")    A.panY = (float)atof(next());
        else if (a == "--panz")    A.panZ = (float)atof(next());
        else if (a == "--frames")  A.frames = atoi(next());
        else if (a == "--preview") A.preview = true;
        else if (a == "--set") {
            std::string kv = next();
            size_t eq = kv.find('=');
            if (eq != std::string::npos)
                A.sets.push_back({ kv.substr(0, eq), atof(kv.c_str() + eq + 1) });
        }
        else { fprintf(stderr, "unknown option: %s\n", a.c_str()); usage(); return 1; }
    }

    if (A.ss < 1) A.ss = 1;
    if (A.ss > 4) A.ss = 4;

    Cfg cfg = baseConfig();
    if (!A.preset.empty() && !applyPreset(cfg, A.preset)) {
        fprintf(stderr, "unknown preset: %s\n", A.preset.c_str());
        return 1;
    }
    if (!A.config.empty() && !loadJson(A.config.c_str(), cfg)) return 1;
    for (auto& kv : A.sets) {
        if (kv.first == "schema") continue;
        cfg.set(kv.first.c_str(), kv.second);
    }

    Params P = buildParams(cfg);
    RenderCfg R{};
    R.width = A.width; R.height = A.height;
    R.steps = A.steps; R.supersample = A.ss; R.tile = A.tile;

    if (!cudaDeviceCountSafe()) {
        fprintf(stderr, "no CUDA device visible. (A CUDA build only sees NVIDIA GPUs.)\n");
        return 1;
    }

    // ------------------------------------------------------------- preview
    if (A.preview) {
#ifndef WITH_GLFW
        fprintf(stderr, "this binary was built without preview support.\n"
                        "build it with:  make preview   (needs libglfw3-dev)\n");
        return 1;
#else
        return runPreview(cfg, A);
#endif
    }

    // ----------------------------------------------------------- turntable
    if (A.frames > 0) {
        std::vector<unsigned char> buf((size_t)A.width * A.height * 3);
        for (int f = 0; f < A.frames; f++) {
            float th = A.theta + 6.283185307f * f / A.frames;
            Camera C = buildCamera(P, th, A.phi, A.zoom, A.panX, A.panY, A.panZ);
            printf("frame %d/%d\n", f + 1, A.frames);
            renderImage(P, C, R, buf.data(), true);
            char path[1024];
            snprintf(path, sizeof(path), "%s/frame_%05d.png", A.outdir.c_str(), f);
            if (!png::write(path, buf.data(), A.width, A.height)) {
                fprintf(stderr, "failed to write %s\n", path);
                return 1;
            }
        }
        printf("done — %d frames in %s\n", A.frames, A.outdir.c_str());
        return 0;
    }

    // --------------------------------------------------------- single still
    printf("devices:\n");
    printDevices();
    printf("render %dx%d  ss%d (%d samples/px)  steps %d  surface %d  tau %.2f\n",
           A.width, A.height, A.ss, A.ss * A.ss, A.steps, P.surface, P.tau);

    std::vector<unsigned char> buf((size_t)A.width * A.height * 3);
    Camera C = buildCamera(P, A.theta, A.phi, A.zoom, A.panX, A.panY, A.panZ);
    auto t0 = std::chrono::steady_clock::now();
    renderImage(P, C, R, buf.data(), true);
    auto t1 = std::chrono::steady_clock::now();
    double secs = std::chrono::duration<double>(t1 - t0).count();
    printf("marched in %.2fs  (%.2f Mrays/s)\n", secs,
           (double)A.width * A.height * A.ss * A.ss / secs / 1e6);

    if (!png::write(A.out.c_str(), buf.data(), A.width, A.height)) {
        fprintf(stderr, "failed to write %s\n", A.out.c_str());
        return 1;
    }
    printf("wrote %s\n", A.out.c_str());
    return 0;
}
