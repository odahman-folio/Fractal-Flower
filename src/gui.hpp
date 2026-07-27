// ============================================================================
// gui.hpp — minimal immediate-mode GUI over legacy OpenGL.
//
// No extra dependencies: GLFW for input, fixed-function GL for quads, the 5x7
// bitmap font for labels. Enough widgets to expose every parameter the HTML
// tool exposes — sliders, cycles, toggles, buttons, collapsible sections, a
// scrolling panel.
//
// Immediate mode: widgets are called every frame and edit their value in place.
// ============================================================================
#pragma once
#include <GLFW/glfw3.h>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <string>
#include "font6x8.hpp"

struct Gui {
    // ---- frame input
    double mx = 0, my = 0;
    bool down = false, prevDown = false, rdown = false, prevRdown = false;
    int winW = 1280, winH = 720;

    // ---- panel layout
    float px = 0, py = 0, pw = 322;
    float cursor = 0;            // running y inside content space
    float scrollY = 0, contentH = 0, wheel = 0;
    bool overPanel = false;
    const void* active = nullptr;  // widget currently dragged

    // ---- theme (warm charcoal + amber, matching the HTML tool)
    float bgR = 0.055f, bgG = 0.048f, bgB = 0.042f;
    float trR = 0.115f, trG = 0.100f, trB = 0.086f;
    float acR = 0.86f,  acG = 0.62f,  acB = 0.26f;
    float txR = 0.90f,  txG = 0.86f,  txB = 0.78f;
    float dimR = 0.55f, dimG = 0.50f, dimB = 0.44f;

    float ROW = 18.0f;
    float GAP = 4.0f;

    // ---------------------------------------------------------------- frame
    void begin(GLFWwindow* w) {
        glfwGetFramebufferSize(w, &winW, &winH);
        glfwGetCursorPos(w, &mx, &my);
        prevDown = down;
        prevRdown = rdown;
        down = glfwGetMouseButton(w, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS;
        rdown = glfwGetMouseButton(w, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
        overPanel = (mx >= px && mx <= px + pw);
        if (!down) active = nullptr;

        if (overPanel && wheel != 0.0f) {
            scrollY -= wheel * 46.0f;
            float maxS = contentH - winH + 24.0f;
            if (maxS < 0) maxS = 0;
            if (scrollY < 0) scrollY = 0;
            if (scrollY > maxS) scrollY = maxS;
        }
        wheel = 0.0f;

        glDisable(GL_TEXTURE_2D);
        glDisable(GL_DEPTH_TEST);
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
        glMatrixMode(GL_PROJECTION); glLoadIdentity();
        glOrtho(0, winW, winH, 0, -1, 1);
        glMatrixMode(GL_MODELVIEW); glLoadIdentity();

        // panel backdrop
        rect(px, py, pw, (float)winH, bgR, bgG, bgB, 0.94f);
        rect(px + pw, py, 1.0f, (float)winH, acR, acG, acB, 0.30f);

        glEnable(GL_SCISSOR_TEST);
        glScissor((int)px, 0, (int)pw, winH);
        cursor = 10.0f - scrollY;
    }

    void end() {
        contentH = cursor + scrollY + 20.0f;
        glDisable(GL_SCISSOR_TEST);
        // scrollbar
        if (contentH > winH) {
            float fr = winH / contentH;
            float h = winH * fr;
            float t = (scrollY / (contentH - winH)) * (winH - h);
            rect(px + pw - 4, t, 3, h, acR, acG, acB, 0.5f);
        }
    }

    bool clickedIn(float x, float y, float w, float h) const {
        return down && !prevDown && mx >= x && mx <= x + w && my >= y && my <= y + h;
    }
    bool rclickedIn(float x, float y, float w, float h) const {
        return rdown && !prevRdown && mx >= x && mx <= x + w && my >= y && my <= y + h;
    }
    bool hoverIn(float x, float y, float w, float h) const {
        return mx >= x && mx <= x + w && my >= y && my <= y + h;
    }

    // ---------------------------------------------------------------- draw
    static void rect(float x, float y, float w, float h,
                     float r, float g, float b, float a = 1.0f) {
        glColor4f(r, g, b, a);
        glBegin(GL_QUADS);
        glVertex2f(x, y); glVertex2f(x + w, y);
        glVertex2f(x + w, y + h); glVertex2f(x, y + h);
        glEnd();
    }

    static void text(const char* s, float x, float y, float sc,
                     float r, float g, float b, float a = 1.0f) {
        glColor4f(r, g, b, a);
        glBegin(GL_QUADS);
        float cx = x;
        for (const char* p = s; *p; p++) {
            char ch = *p;
            if (ch >= 'a' && ch <= 'z') ch -= 32;
            int idx = ch - 32;
            if (idx < 0 || idx > 63) { cx += 6 * sc; continue; }
            for (int row = 0; row < 7; row++) {
                unsigned char bits = FONT6X8[idx][row];
                for (int col = 0; col < 5; col++) {
                    if (!(bits & (1 << (4 - col)))) continue;
                    float qx = cx + col * sc, qy = y + row * sc;
                    glVertex2f(qx, qy); glVertex2f(qx + sc, qy);
                    glVertex2f(qx + sc, qy + sc); glVertex2f(qx, qy + sc);
                }
            }
            cx += 6 * sc;
        }
        glEnd();
    }

    static float textW(const char* s, float sc) { return (float)strlen(s) * 6 * sc; }

    // -------------------------------------------------------------- widgets
    void gap(float h = 6.0f) { cursor += h; }

    void title(const char* s) {
        text(s, px + 12, cursor + 2, 2.0f, acR, acG, acB);
        cursor += 22;
    }

    void caption(const char* s) {
        text(s, px + 12, cursor + 2, 1.0f, dimR, dimG, dimB);
        cursor += 12;
    }

    bool section(const char* label, bool* open) {
        float x = px + 8, y = cursor, w = pw - 22, h = 20;
        bool hov = hoverIn(x, y, w, h);
        rect(x, y, w, h, trR, trG, trB, hov ? 1.0f : 0.8f);
        rect(x, y, 2, h, acR, acG, acB, *open ? 1.0f : 0.35f);
        text(*open ? "-" : "+", x + 8, y + 6, 1.2f, acR, acG, acB);
        text(label, x + 22, y + 6, 1.3f, txR, txG, txB);
        if (clickedIn(x, y, w, h)) *open = !*open;
        cursor += h + 4;
        return *open;
    }

    // Track-style slider: label and value read out over the fill.
    bool slider(const char* label, double* v, double lo, double hi,
                double step = 0.0, int decimals = 2) {
        float x = px + 14, y = cursor, w = pw - 34, h = ROW;
        bool changed = false;
        if (clickedIn(x, y, w, h)) active = (const void*)v;
        if (active == (const void*)v && down) {
            double t = (mx - x) / w;
            if (t < 0) t = 0;
            if (t > 1) t = 1;
            double nv = lo + t * (hi - lo);
            if (step > 0) nv = lo + step * floor((nv - lo) / step + 0.5);
            if (nv != *v) { *v = nv; changed = true; }
        }
        double t = (hi > lo) ? (*v - lo) / (hi - lo) : 0.0;
        if (t < 0) t = 0;
        if (t > 1) t = 1;
        rect(x, y, w, h, trR, trG, trB, 1.0f);
        rect(x, y, w * (float)t, h, acR, acG, acB, 0.30f);
        rect(x + w * (float)t - 1, y, 2, h, acR, acG, acB, 0.95f);
        text(label, x + 6, y + 5, 1.0f, txR, txG, txB);
        char buf[48];
        if (decimals == 0) snprintf(buf, sizeof(buf), "%d", (int)lround(*v));
        else snprintf(buf, sizeof(buf), "%.*f", decimals, *v);
        text(buf, x + w - textW(buf, 1.0f) - 6, y + 5, 1.0f, acR, acG, acB);
        cursor += h + GAP;
        return changed;
    }

    // Click cycles forward, right-click backward.
    bool cycle(const char* label, int* idx, const char* const* names, int n) {
        float x = px + 14, y = cursor, w = pw - 34, h = ROW;
        bool hov = hoverIn(x, y, w, h), changed = false;
        rect(x, y, w, h, trR, trG, trB, hov ? 1.0f : 0.85f);
        if (clickedIn(x, y, w, h))  { *idx = (*idx + 1) % n; changed = true; }
        if (rclickedIn(x, y, w, h)) { *idx = (*idx + n - 1) % n; changed = true; }
        text(label, x + 6, y + 5, 1.0f, dimR, dimG, dimB);
        const char* nm = names[(*idx % n + n) % n];
        text(nm, x + w - textW(nm, 1.0f) - 6, y + 5, 1.0f, acR, acG, acB);
        cursor += h + GAP;
        return changed;
    }

    bool toggle(const char* label, double* v) {
        float x = px + 14, y = cursor, w = pw - 34, h = ROW;
        bool on = *v != 0.0, hov = hoverIn(x, y, w, h), changed = false;
        rect(x, y, w, h, trR, trG, trB, hov ? 1.0f : 0.85f);
        if (on) rect(x, y, w, h, acR, acG, acB, 0.18f);
        if (clickedIn(x, y, w, h)) { *v = on ? 0.0 : 1.0; changed = true; }
        text(label, x + 6, y + 5, 1.0f, txR, txG, txB);
        const char* s = on ? "ON" : "OFF";
        text(s, x + w - textW(s, 1.0f) - 6, y + 5, 1.0f,
             on ? acR : dimR, on ? acG : dimG, on ? acB : dimB);
        cursor += h + GAP;
        return changed;
    }

    // cols=1 full width; call with col index for side-by-side buttons
    bool button(const char* label, int col = 0, int cols = 1) {
        float fw = pw - 34;
        float w = (fw - 6 * (cols - 1)) / cols;
        float x = px + 14 + col * (w + 6), y = cursor, h = ROW + 3;
        bool hov = hoverIn(x, y, w, h);
        rect(x, y, w, h, hov ? 0.20f : 0.14f, hov ? 0.16f : 0.12f, hov ? 0.09f : 0.09f, 1.0f);
        rect(x, y, w, 1, acR, acG, acB, hov ? 0.9f : 0.35f);
        text(label, x + (w - textW(label, 1.1f)) * 0.5f, y + 6, 1.1f, txR, txG, txB);
        bool hit = clickedIn(x, y, w, h);
        if (col == cols - 1) cursor += h + GAP;
        return hit;
    }
    // Segmented row of short options; returns true if the selection changed.
    bool segment(int* idx, const char* const* names, int n) {
        float fw = pw - 34;
        float w = (fw - 4 * (n - 1)) / n, h = ROW, y = cursor;
        bool changed = false;
        for (int i = 0; i < n; i++) {
            float x = px + 14 + i * (w + 4);
            bool sel = (*idx == i), hov = hoverIn(x, y, w, h);
            rect(x, y, w, h, trR, trG, trB, hov || sel ? 1.0f : 0.8f);
            if (sel) rect(x, y, w, h, acR, acG, acB, 0.26f);
            rect(x, y + h - 2, w, 2, acR, acG, acB, sel ? 1.0f : 0.0f);
            text(names[i], x + (w - textW(names[i], 1.0f)) * 0.5f, y + 5, 1.0f,
                 sel ? txR : dimR, sel ? txG : dimG, sel ? txB : dimB);
            if (clickedIn(x, y, w, h) && !sel) { *idx = i; changed = true; }
        }
        cursor += h + GAP;
        return changed;
    }

    // Read-out row, no interaction.
    void readout(const char* label, const char* value) {
        float x = px + 14, y = cursor, w = pw - 34;
        text(label, x + 6, y + 4, 1.0f, dimR, dimG, dimB);
        text(value, x + w - textW(value, 1.0f) - 6, y + 4, 1.0f, txR, txG, txB);
        cursor += 15;
    }
};
