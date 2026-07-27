// ============================================================================
// preview.hpp — interactive window: live GPU render + full control panel.
//
// Included by main.cu after `Args` is declared (textual include, so it can use
// it directly). Only compiled when WITH_GLFW is defined.
//
// The panel edits the same flat Cfg that the JSON files hold, and Params are
// rebuilt from it every frame — so everything reachable in the HTML tool is
// reachable here, and SAVE CONFIG round-trips back to the browser.
//
// Frame order matters: the CUDA image is blitted first, then the panel is drawn
// over it in the same frame. Widget edits therefore land on the *next* frame's
// render, which at interactive rates is invisible.
// ============================================================================
#pragma once
#ifdef WITH_GLFW

#include <GLFW/glfw3.h>
#include <chrono>
#include <vector>
#include "gui.hpp"
#include "config.hpp"
#include "render.h"
#include "png.hpp"

static Gui g_gui;
static void scrollCb(GLFWwindow*, double, double dy) { g_gui.wheel += (float)dy; }

static const char* const FRACTAL_NAMES[8] = {
    "SMOOTH", "MANDELBULB", "JULIA 3D", "MENGER",
    "SIERPINSKI", "MANDELBOX", "APOLLONIAN", "KLEINIAN"
};
static const char* const SURFACE_NAMES[4] = { "DEFORM", "BOUNDARY", "PURE", "LEVEL SET" };
static const char* const PART_NAMES[4] = { "STEM", "PETAL", "LEAF", "CORE" };
static const char* const PART_KEYS[4] = { "stem", "petal", "leaf", "core" };

static int runPreview(Cfg& cfg, Args& A) {
    if (!glfwInit()) { fprintf(stderr, "glfwInit failed\n"); return 1; }
    GLFWwindow* win = glfwCreateWindow(1600, 900, "fractal flower — CUDA", nullptr, nullptr);
    if (!win) { fprintf(stderr, "window creation failed\n"); glfwTerminate(); return 1; }
    glfwMakeContextCurrent(win);
    glfwSwapInterval(1);
    glfwSetScrollCallback(win, scrollCb);

    printf("build: gui-1  (control panel enabled)\n");
    printf("GL: %s / %s\n", (const char*)glGetString(GL_RENDERER),
           (const char*)glGetString(GL_VERSION));
    printf("panel: ON  —  TAB toggles it\n");

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);

    GpuFrame frame;
    float theta = A.theta, phi = A.phi;
    double zoom = A.zoom;
    double scale = 0.45;
    double pSteps = A.steps > 150 ? 150 : A.steps;
    int part = 1, presetIdx = 0;
    bool showPanel = true, dragging = false, panning = false;
    double lastX = 0, lastY = 0, lastPX = 0, lastPY = 0;
    float panX = 0, panY = 0, panZ = 0;

    int schemaIdx = 0;
    for (int i = 0; i < NUM_SCHEMAS; i++)
        if (cfg.schema == SCHEMAS[i].id) schemaIdx = i;

    bool sSurface = true, sPart = true, sBloom = false, sColor = false,
         sLight = false, sRender = true;

    auto now = []() {
        return std::chrono::duration<double>(
                   std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    double fps = 0, lastT = now();
    char statusMsg[200];
    snprintf(statusMsg, sizeof(statusMsg), "DRAG ORBIT  MIDDLE/RIGHT-DRAG PAN  SCROLL ZOOM  F RESET  TAB PANEL");
    double statusUntil = now() + 6.0;
    auto say = [&](const char* m) {
        snprintf(statusMsg, sizeof(statusMsg), "%s", m);
        statusUntil = now() + 4.0;
    };

    while (!glfwWindowShouldClose(win)) {
        glfwPollEvents();
        int winW, winH;
        glfwGetFramebufferSize(win, &winW, &winH);
        if (winW < 16 || winH < 16) { glfwWaitEvents(); continue; }

        // ------------------------------------------------------------ keys
        static bool pTab = false, pM = false, pR = false, pF = false;
        bool kTab = glfwGetKey(win, GLFW_KEY_TAB) == GLFW_PRESS;
        if (kTab && !pTab) showPanel = !showPanel;
        pTab = kTab;
        bool kM = glfwGetKey(win, GLFW_KEY_M) == GLFW_PRESS;
        if (kM && !pM) cfg.set("surface", ((int)cfg.get("surface", 3) + 1) % 4);
        pM = kM;
        bool kR = glfwGetKey(win, GLFW_KEY_R) == GLFW_PRESS;
        if (kR && !pR) { mutate(cfg);
            for (int i = 0; i < NUM_SCHEMAS; i++)
                if (cfg.schema == SCHEMAS[i].id) schemaIdx = i;
            say("MUTATED"); }
        pR = kR;
        bool kF = glfwGetKey(win, GLFW_KEY_F) == GLFW_PRESS;
        if (kF && !pF) {
            panX = panY = panZ = 0.0f;
            theta = A.theta; phi = A.phi; zoom = A.zoom;
            say("VIEW RESET");
        }
        pF = kF;
        if (glfwGetKey(win, GLFW_KEY_Q) == GLFW_PRESS ||
            glfwGetKey(win, GLFW_KEY_ESCAPE) == GLFW_PRESS) break;

        // --------------------------------------------------- camera input
        double mx, my;
        glfwGetCursorPos(win, &mx, &my);
        float panelW = showPanel ? g_gui.pw : 0.0f;
        bool overPanel = showPanel && mx <= panelW;
        int mb = glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_LEFT);
        if (mb == GLFW_PRESS && !overPanel) {
            if (!dragging) { dragging = true; lastX = mx; lastY = my; }
            theta -= (float)(mx - lastX) * 0.006f;
            phi = dclampfHost(phi + (float)(my - lastY) * 0.005f, -1.35f, 1.35f);
            lastX = mx; lastY = my;
        } else if (mb != GLFW_PRESS) dragging = false;
        if (!overPanel && g_gui.wheel != 0.0f) {
            zoom = dclampfHost((float)(zoom * (1.0 - g_gui.wheel * 0.09)), 0.3f, 3.0f);
            g_gui.wheel = 0.0f;
        }

        // middle- or right-drag pans, as does shift+left-drag
        bool wantPan = !overPanel &&
            (glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS ||
             glfwGetMouseButton(win, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS ||
             (mb == GLFW_PRESS &&
              (glfwGetKey(win, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS ||
               glfwGetKey(win, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS)));
        if (wantPan) {
            if (!panning) { panning = true; lastPX = mx; lastPY = my; }
            Params PP = buildParams(cfg);
            panDelta(PP, theta, phi, (float)zoom,
                     (float)(mx - lastPX), (float)(my - lastPY), winH,
                     &panX, &panY, &panZ);
            lastPX = mx; lastPY = my;
            dragging = false;
        } else panning = false;

        // ------------------------------------------------------ GPU frame
        Params P = buildParams(cfg);
        int rw = (int)(winW * scale), rh = (int)(winH * scale);
        if (rw < 32) rw = 32;
        if (rh < 32) rh = 32;
        frame.resize(rw, rh);
        RenderCfg PR{};
        PR.width = rw; PR.height = rh; PR.supersample = 1;
        PR.steps = (int)pSteps; PR.tile = A.tile;
        Camera C = buildCamera(P, theta, phi, (float)zoom, panX, panY, panZ);
        frame.render(P, C, PR);

        // ------------------------------------------------------ composite
        glDisable(GL_SCISSOR_TEST);
        glDisable(GL_BLEND);
        glViewport(0, 0, winW, winH);
        glClearColor(0.02f, 0.02f, 0.02f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_TEXTURE_2D);
        glColor4f(1, 1, 1, 1);
        glBindTexture(GL_TEXTURE_2D, tex);
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGB, rw, rh, 0, GL_RGB,
                     GL_UNSIGNED_BYTE, frame.host);
        glMatrixMode(GL_PROJECTION); glLoadIdentity();
        glMatrixMode(GL_MODELVIEW);  glLoadIdentity();
        glBegin(GL_QUADS);
        glTexCoord2f(0, 1); glVertex2f(-1, -1);
        glTexCoord2f(1, 1); glVertex2f( 1, -1);
        glTexCoord2f(1, 0); glVertex2f( 1,  1);
        glTexCoord2f(0, 0); glVertex2f(-1,  1);
        glEnd();
        glDisable(GL_TEXTURE_2D);

        // ------------------------------------------------------ panel pass
        bool doStill = false, doCfg = false;
        if (showPanel) {
            g_gui.begin(win);
            g_gui.title("FRACTAL FLOWER");
            g_gui.caption("CLICK CYCLES FORWARD  RIGHT-CLICK BACK");
            g_gui.gap(6);

            double* dSurface = cfg.ref("surface", 3);
            int surfaceIdx = (int)*dSurface;

            if (g_gui.section("SURFACE", &sSurface)) {
                if (g_gui.cycle("MODE", &surfaceIdx, SURFACE_NAMES, 4))
                    *dSurface = surfaceIdx;
                if (surfaceIdx == 3)
                    g_gui.slider("THRESHOLD", cfg.ref("tau", 0.35), 0.02, 0.95);
                if (surfaceIdx == 0)
                    g_gui.slider("RELIEF", cfg.ref("relief", 1.0), 0.0, 2.5);
                g_gui.gap(4);
            }

            if (g_gui.section("FRACTAL PER PART", &sPart)) {
                g_gui.segment(&part, PART_NAMES, 4);
                char k[32];
                snprintf(k, sizeof(k), "%sType", PART_KEYS[part]);
                double* dt = cfg.ref(k, 1);
                int t = (int)*dt;
                if (g_gui.cycle("TYPE", &t, FRACTAL_NAMES, 8)) *dt = t;
                snprintf(k, sizeof(k), "%sIter", PART_KEYS[part]);
                g_gui.slider("ITERATIONS", cfg.ref(k, 6), 2, 14, 1, 0);
                snprintf(k, sizeof(k), "%sDet", PART_KEYS[part]);
                g_gui.slider("DETAIL SCALE", cfg.ref(k, 2.0), 0.4, 5.0);
                snprintf(k, sizeof(k), "%sPrm", PART_KEYS[part]);
                g_gui.slider("SHAPE", cfg.ref(k, 8.0), 1.0, 12.0);
                snprintf(k, sizeof(k), "%sHue", PART_KEYS[part]);
                g_gui.slider("RAMP OFFSET", cfg.ref(k, 0.0), 0.0, 1.0);
                g_gui.gap(4);
            }

            if (g_gui.section("BLOOM GEOMETRY", &sBloom)) {
                g_gui.caption("STEM");
                g_gui.slider("HEIGHT", cfg.ref("stemH", 2.5), 0.6, 5.0);
                g_gui.slider("RADIUS", cfg.ref("stemR", 0.14), 0.03, 0.45);
                g_gui.slider("SWAY", cfg.ref("sway", 0.06), 0.0, 0.4);
                g_gui.caption("PETALS");
                g_gui.slider("COUNT", cfg.ref("petalCount", 6), 1, 16, 1, 0);
                g_gui.slider("LENGTH", cfg.ref("petalLen", 1.35), 0.3, 2.6);
                g_gui.slider("WIDTH", cfg.ref("petalW", 0.44), 0.06, 1.2);
                g_gui.slider("CURL", cfg.ref("petalCurl", 0.35), -0.6, 1.4);
                g_gui.slider("PITCH", cfg.ref("petalPitch", 0.28), -0.4, 1.0);
                g_gui.caption("LEAVES");
                g_gui.slider("COUNT", cfg.ref("leafCount", 3), 0, 8, 1, 0);
                g_gui.slider("SIZE", cfg.ref("leafSize", 0.85), 0.2, 1.8);
                g_gui.slider("DROOP", cfg.ref("leafDroop", 0.18), -0.4, 0.9);
                g_gui.caption("CORE");
                g_gui.slider("SIZE", cfg.ref("coreSz", 0.34), 0.05, 0.9);
                g_gui.gap(4);
            }

            if (g_gui.section("COLOUR", &sColor)) {
                const char* schemaLabels[NUM_SCHEMAS];
                for (int i = 0; i < NUM_SCHEMAS; i++) schemaLabels[i] = SCHEMAS[i].id;
                if (g_gui.cycle("SCHEMA", &schemaIdx, schemaLabels, NUM_SCHEMAS))
                    cfg.schema = SCHEMAS[schemaIdx].id;
                g_gui.slider("RAMP SHIFT", cfg.ref("shift", 0.0), 0.0, 1.0);
                g_gui.slider("RAMP SPREAD", cfg.ref("spread", 0.8), 0.0, 3.0);
                g_gui.slider("SATURATION", cfg.ref("sat", 1.0), 0.0, 1.6);
                g_gui.gap(4);
            }

            if (g_gui.section("LIGHT", &sLight)) {
                g_gui.slider("SUN AZIMUTH", cfg.ref("sunAz", 0.9), -3.14, 3.14);
                g_gui.slider("SUN ELEVATION", cfg.ref("sunEl", 0.75), -0.4, 1.5);
                g_gui.slider("AMBIENT", cfg.ref("amb", 0.24), 0.0, 0.8);
                g_gui.slider("OCCLUSION", cfg.ref("ao", 0.7), 0.0, 1.4);
                g_gui.slider("FOG", cfg.ref("fog", 0.055), 0.0, 0.25);
                g_gui.slider("GLOW", cfg.ref("glow", 0.35), 0.0, 1.5);
                g_gui.toggle("SHADOWS", cfg.ref("shadow", 1));
                g_gui.gap(4);
            }

            if (g_gui.section("RENDER", &sRender)) {
                g_gui.slider("ZOOM", &zoom, 0.3, 3.0);
                g_gui.slider("PREVIEW RES", &scale, 0.15, 1.0);
                g_gui.slider("PREVIEW STEPS", &pSteps, 40, 400, 10, 0);
                if (g_gui.button("RESET VIEW")) {
                    panX = panY = panZ = 0.0f;
                    theta = A.theta; phi = A.phi; zoom = A.zoom;
                }
                g_gui.gap(2);
                g_gui.cycle("PRESET", &presetIdx, PRESET_NAMES, NUM_PRESETS);
                if (g_gui.button("APPLY", 0, 2)) {
                    loadPreset(cfg, PRESET_NAMES[presetIdx]);
                    for (int i = 0; i < NUM_SCHEMAS; i++)
                        if (cfg.schema == SCHEMAS[i].id) schemaIdx = i;
                    say("PRESET APPLIED");
                }
                if (g_gui.button("MUTATE", 1, 2)) {
                    mutate(cfg);
                    for (int i = 0; i < NUM_SCHEMAS; i++)
                        if (cfg.schema == SCHEMAS[i].id) schemaIdx = i;
                    say("MUTATED");
                }
                char lbl[64];
                snprintf(lbl, sizeof(lbl), "SAVE %dX%d PNG", A.width, A.height);
                doStill = g_gui.button(lbl);
                doCfg = g_gui.button("SAVE CONFIG JSON");
                g_gui.gap(4);
            }

            char b[96];
            snprintf(b, sizeof(b), "%.0f", fps);
            g_gui.readout("FPS", b);
            snprintf(b, sizeof(b), "%dX%d", rw, rh);
            g_gui.readout("PREVIEW", b);
            snprintf(b, sizeof(b), "%dX%d SS%d", A.width, A.height, A.ss);
            g_gui.readout("STILL", b);
            g_gui.end();
        }

        // ----------------------------------------------------- status line
        if (now() < statusUntil) {
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glMatrixMode(GL_PROJECTION); glLoadIdentity();
            glOrtho(0, winW, winH, 0, -1, 1);
            glMatrixMode(GL_MODELVIEW); glLoadIdentity();
            float tw = Gui::textW(statusMsg, 1.1f);
            float bx = panelW + 16;
            Gui::rect(bx, winH - 32.0f, tw + 16, 22, 0.05f, 0.045f, 0.04f, 0.82f);
            Gui::text(statusMsg, bx + 8, winH - 25.0f, 1.1f, 0.86f, 0.62f, 0.26f);
        }

        glfwSwapBuffers(win);

        // -------------------------------------------- deferred long actions
        if (doCfg) {
            if (saveJson("flower_config.json", cfg)) say("WROTE FLOWER_CONFIG.JSON");
            else say("COULD NOT WRITE CONFIG");
        }
        if (doStill) {
            printf("rendering %dx%d ss%d ...\n", A.width, A.height, A.ss);
            Params SP = buildParams(cfg);
            Camera SC = buildCamera(SP, theta, phi, (float)zoom, panX, panY, panZ);
            RenderCfg SR{};
            SR.width = A.width; SR.height = A.height;
            SR.steps = A.steps; SR.supersample = A.ss; SR.tile = A.tile;
            std::vector<unsigned char> buf((size_t)A.width * A.height * 3);
            renderImage(SP, SC, SR, buf.data(), true);
            if (png::write(A.out.c_str(), buf.data(), A.width, A.height)) {
                char m[240];
                snprintf(m, sizeof(m), "WROTE %s", A.out.c_str());
                say(m);
                printf("wrote %s\n", A.out.c_str());
            } else say("FAILED TO WRITE PNG");
            lastT = now();
        }

        double t = now();
        double dt = t - lastT;
        lastT = t;
        if (dt > 0) fps = fps * 0.9 + (1.0 / dt) * 0.1;
    }

    frame.release();
    glfwDestroyWindow(win);
    glfwTerminate();
    return 0;
}

#endif  // WITH_GLFW
