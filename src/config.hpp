// ============================================================================
// config.hpp — host-side: colour schemas, presets, flat-JSON loader.
//
// The interactive GUI's "COPY CONFIG" button puts a flat JSON object on the
// clipboard; save it to a file and pass it with --config. Any key you omit
// falls back to the BASE values below, so partial configs are fine.
// ============================================================================
#pragma once
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>
#include <string>
#include <map>
#include <vector>
#include "flower.cuh"

struct Schema {
    const char* id;
    float a[3], b[3], c[3], d[3], bg1[3], bg2[3];
};

static const Schema SCHEMAS[] = {
    { "botanical", {0.42f,0.50f,0.36f}, {0.36f,0.40f,0.26f}, {1.00f,1.00f,0.80f}, {0.10f,0.24f,0.42f}, {0.0023f,0.0029f,0.0036f}, {0.0065f,0.0078f,0.0072f} },
    { "twilight",  {0.50f,0.42f,0.56f}, {0.40f,0.30f,0.44f}, {1.00f,1.00f,1.00f}, {0.00f,0.14f,0.30f}, {0.0026f,0.0018f,0.0052f}, {0.0104f,0.0065f,0.0143f} },
    { "ember",     {0.52f,0.30f,0.20f}, {0.50f,0.34f,0.20f}, {1.00f,0.90f,0.70f}, {0.00f,0.10f,0.20f}, {0.0039f,0.0018f,0.0013f}, {0.0143f,0.0065f,0.0033f} },
    { "glacier",   {0.42f,0.50f,0.60f}, {0.30f,0.34f,0.40f}, {1.00f,1.00f,1.00f}, {0.55f,0.60f,0.70f}, {0.0021f,0.0031f,0.0044f}, {0.0078f,0.0111f,0.0143f} },
    { "bone",      {0.56f,0.54f,0.50f}, {0.40f,0.39f,0.36f}, {1.00f,1.00f,1.00f}, {0.00f,0.02f,0.05f}, {0.0029f,0.0027f,0.0026f}, {0.0097f,0.0094f,0.0088f} },
    { "neon",      {0.50f,0.50f,0.50f}, {0.48f,0.48f,0.48f}, {1.00f,1.00f,1.00f}, {0.00f,0.33f,0.67f}, {0.0016f,0.0018f,0.0031f}, {0.0052f,0.0039f,0.0117f} },
    { "oxide",     {0.46f,0.38f,0.30f}, {0.34f,0.30f,0.24f}, {0.90f,1.00f,1.10f}, {0.15f,0.30f,0.50f}, {0.0031f,0.0026f,0.0021f}, {0.0104f,0.0085f,0.0065f} },
    { "abyss",     {0.30f,0.36f,0.44f}, {0.34f,0.36f,0.42f}, {0.90f,1.05f,1.20f}, {0.20f,0.42f,0.62f}, {0.0010f,0.0016f,0.0023f}, {0.0039f,0.0059f,0.0078f} },
};
static const int NUM_SCHEMAS = (int)(sizeof(SCHEMAS) / sizeof(SCHEMAS[0]));

// A config is just a name -> number/string bag; identical to the GUI's state.
struct Cfg {
    std::map<std::string, double> num;
    std::string schema = "botanical";

    double get(const char* k, double dflt) const {
        auto it = num.find(k);
        return it == num.end() ? dflt : it->second;
    }
    void set(const char* k, double v) { num[k] = v; }

    // Stable pointer to a key's storage, inserting the default if absent.
    // std::map nodes never move, so GUI widgets can hold these across frames.
    double* ref(const char* k, double dflt) {
        auto it = num.find(k);
        if (it == num.end()) it = num.emplace(k, dflt).first;
        return &it->second;
    }
};

static bool saveJson(const char* path, const Cfg& c) {
    FILE* f = fopen(path, "wb");
    if (!f) return false;
    fprintf(f, "{\n  \"schema\": \"%s\"", c.schema.c_str());
    for (auto& kv : c.num) {
        double v = kv.second;
        if (v == floor(v) && fabs(v) < 1e9)
            fprintf(f, ",\n  \"%s\": %d", kv.first.c_str(), (int)v);
        else
            fprintf(f, ",\n  \"%s\": %.5g", kv.first.c_str(), v);
    }
    fprintf(f, "\n}\n");
    fclose(f);
    return true;
}

// ------------------------------------------------------------- BASE defaults
static Cfg baseConfig() {
    Cfg c;
    c.schema = "botanical";
    c.set("stemType", 2);  c.set("stemIter", 7);  c.set("stemDet", 1.5);  c.set("stemPrm", 8);   c.set("stemHue", 0.73);
    c.set("petalType", 1); c.set("petalIter", 7); c.set("petalDet", 2.2); c.set("petalPrm", 8);  c.set("petalHue", 0.85);
    c.set("leafType", 3);  c.set("leafIter", 5);  c.set("leafDet", 1.6);  c.set("leafPrm", 3);   c.set("leafHue", 0.0);
    c.set("coreType", 6);  c.set("coreIter", 6);  c.set("coreDet", 2.4);  c.set("corePrm", 1.2); c.set("coreHue", 0.53);
    c.set("stemH", 2.5);   c.set("stemR", 0.14);  c.set("sway", 0.06);
    c.set("petalCount", 6); c.set("petalLen", 1.35); c.set("petalW", 0.44);
    c.set("petalCurl", 0.35); c.set("petalPitch", 0.28);
    c.set("leafCount", 3); c.set("leafSize", 0.85); c.set("leafDroop", 0.18);
    c.set("coreSz", 0.34); c.set("relief", 1.0);
    c.set("surface", 3);   c.set("tau", 0.35);
    c.set("shift", 0.0);   c.set("spread", 0.8);  c.set("sat", 1.0);
    c.set("sunAz", 0.9);   c.set("sunEl", 0.75);
    c.set("amb", 0.24);    c.set("ao", 0.7);      c.set("fog", 0.055); c.set("glow", 0.35);
    c.set("shadow", 1);
    return c;
}

// ----------------------------------------------------------------- presets
static const char* PRESET_NAMES[] = { "botanic", "twilight", "ember", "machine" };
static const int NUM_PRESETS = 4;

static bool applyPreset(Cfg& c, const std::string& name) {
    if (name == "botanic") return true;
    if (name == "twilight") {
        c.schema = "twilight";
        c.set("stemType", 2); c.set("stemPrm", 6.2);
        c.set("petalType", 5); c.set("petalPrm", 2.1); c.set("petalIter", 8); c.set("petalDet", 1.6);
        c.set("leafType", 4); c.set("leafPrm", 2.0);
        c.set("coreType", 1); c.set("coreDet", 3.2);
        c.set("petalCount", 8); c.set("petalCurl", 0.6);
        c.set("spread", 1.8); c.set("shift", 0.15); c.set("glow", 0.6); c.set("fog", 0.09);
        return true;
    }
    if (name == "ember") {
        c.schema = "ember";
        c.set("stemType", 7); c.set("stemPrm", 1.0); c.set("stemDet", 2.2);
        c.set("petalType", 6); c.set("petalPrm", 1.3); c.set("petalIter", 8); c.set("petalDet", 2.8);
        c.set("leafType", 6); c.set("leafPrm", 1.15);
        c.set("coreType", 5); c.set("corePrm", 2.4);
        c.set("petalCount", 5); c.set("petalLen", 1.6); c.set("petalCurl", 0.8); c.set("petalPitch", 0.5);
        c.set("spread", 2.4); c.set("glow", 0.85); c.set("amb", 0.18); c.set("fog", 0.11);
        return true;
    }
    if (name == "machine") {
        c.schema = "bone";
        c.set("stemType", 3); c.set("stemIter", 5); c.set("stemDet", 1.2);
        c.set("petalType", 3); c.set("petalIter", 5); c.set("petalDet", 1.4);
        c.set("leafType", 5); c.set("leafPrm", 2.2);
        c.set("coreType", 4); c.set("corePrm", 2.0);
        c.set("petalCount", 4); c.set("petalW", 0.95); c.set("petalCurl", -0.1); c.set("petalPitch", 0.05);
        c.set("sat", 0.45); c.set("ao", 1.1); c.set("glow", 0.1); c.set("fog", 0.03);
        return true;
    }
    return false;
}

// Reset to BASE, then apply — matches the GUI's preset buttons.
static bool loadPreset(Cfg& c, const std::string& name) {
    Cfg fresh = baseConfig();
    if (!applyPreset(fresh, name)) return false;
    c = fresh;
    return true;
}

// Randomly perturb the fractal choice and shape — the GUI's MUTATE button.
static void mutate(Cfg& c) {
    auto rnd = []() { return rand() / (double)RAND_MAX; };
    const char* tk[4] = { "stemType", "petalType", "leafType", "coreType" };
    const char* mk[4] = { "stemPrm",  "petalPrm",  "leafPrm",  "corePrm"  };
    const char* dk[4] = { "stemDet",  "petalDet",  "leafDet",  "coreDet"  };
    const char* hk[4] = { "stemHue",  "petalHue",  "leafHue",  "coreHue"  };
    for (int i = 0; i < 4; i++) {
        if (rnd() < 0.6) c.set(tk[i], 1 + (int)(rnd() * 7));
        c.set(mk[i], 1.0 + rnd() * 8.0);
        c.set(dk[i], 1.0 + rnd() * 2.4);
        c.set(hk[i], rnd());
    }
    c.set("petalCount", 3 + (int)(rnd() * 10));
    c.set("petalCurl", -0.4 + rnd() * 1.6);
    c.set("petalPitch", -0.2 + rnd() * 1.0);
    c.set("petalLen", 0.7 + rnd() * 1.4);
    c.set("petalW", 0.15 + rnd() * 0.9);
    c.set("tau", 0.15 + rnd() * 0.6);
    c.set("spread", 0.3 + rnd() * 2.4);
    c.schema = SCHEMAS[(int)(rnd() * NUM_SCHEMAS) % NUM_SCHEMAS].id;
}

// ------------------------------------------------------- flat JSON reader
// Deliberately minimal: the GUI emits a single flat object of numbers and one
// string ("schema"). Nested objects/arrays are skipped rather than parsed.
static bool loadJson(const char* path, Cfg& c) {
    FILE* f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "config: cannot open %s\n", path); return false; }
    std::string s;
    char buf[4096]; size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) s.append(buf, n);
    fclose(f);

    size_t i = 0;
    auto skipWs = [&]() { while (i < s.size() && (unsigned char)s[i] <= ' ') i++; };
    while (i < s.size()) {
        // find next quoted key
        while (i < s.size() && s[i] != '"') i++;
        if (i >= s.size()) break;
        size_t ks = ++i;
        while (i < s.size() && s[i] != '"') i++;
        if (i >= s.size()) break;
        std::string key = s.substr(ks, i - ks);
        i++;
        skipWs();
        if (i >= s.size() || s[i] != ':') continue;
        i++; skipWs();
        if (i >= s.size()) break;

        if (s[i] == '"') {
            size_t vs = ++i;
            while (i < s.size() && s[i] != '"') i++;
            std::string val = s.substr(vs, i - vs);
            if (i < s.size()) i++;
            if (key == "schema") c.schema = val;
        } else if (s[i] == '{' || s[i] == '[') {
            int depth = 0;
            while (i < s.size()) {
                if (s[i] == '{' || s[i] == '[') depth++;
                else if (s[i] == '}' || s[i] == ']') { depth--; if (!depth) { i++; break; } }
                i++;
            }
        } else if (!strncmp(s.c_str() + i, "true", 4)) {
            c.set(key.c_str(), 1); i += 4;
        } else if (!strncmp(s.c_str() + i, "false", 5)) {
            c.set(key.c_str(), 0); i += 5;
        } else if (!strncmp(s.c_str() + i, "null", 4)) {
            i += 4;
        } else {
            char* end = nullptr;
            double v = strtod(s.c_str() + i, &end);
            if (end && end != s.c_str() + i) { c.set(key.c_str(), v); i = end - s.c_str(); }
            else i++;
        }
    }
    return true;
}

// ------------------------------------------------ Cfg -> device Params
static Params buildParams(const Cfg& c) {
    Params P{};
    const char* tk[4] = { "stemType", "petalType", "leafType", "coreType" };
    const char* ik[4] = { "stemIter", "petalIter", "leafIter", "coreIter" };
    const char* dk[4] = { "stemDet",  "petalDet",  "leafDet",  "coreDet"  };
    const char* mk[4] = { "stemPrm",  "petalPrm",  "leafPrm",  "corePrm"  };
    const char* hk[4] = { "stemHue",  "petalHue",  "leafHue",  "coreHue"  };
    for (int i = 0; i < 4; i++) {
        P.type[i] = (int)c.get(tk[i], 0);
        P.iter[i] = (int)c.get(ik[i], 6);
        P.det[i]  = (float)c.get(dk[i], 2.0);
        P.prm[i]  = (float)c.get(mk[i], 8.0);
        P.hue[i]  = (float)c.get(hk[i], 0.0);
    }
    P.stemH = (float)c.get("stemH", 2.5);
    P.stemR = (float)c.get("stemR", 0.14);
    P.sway  = (float)c.get("sway", 0.06);
    P.petalCount = (float)c.get("petalCount", 6);
    P.petalLen   = (float)c.get("petalLen", 1.35);
    P.petalW     = (float)c.get("petalW", 0.44);
    P.petalCurl  = (float)c.get("petalCurl", 0.35);
    P.petalPitch = (float)c.get("petalPitch", 0.28);
    P.leafCount  = (int)c.get("leafCount", 3);
    P.leafSize   = (float)c.get("leafSize", 0.85);
    P.leafDroop  = (float)c.get("leafDroop", 0.18);
    P.coreSz     = (float)c.get("coreSz", 0.34);
    P.relief     = (float)c.get("relief", 1.0);
    P.surface    = (int)c.get("surface", 3);
    P.tau        = (float)c.get("tau", 0.35);
    P.shift      = (float)c.get("shift", 0.0);
    P.spread     = (float)c.get("spread", 0.8);
    P.sat        = (float)c.get("sat", 1.0);
    P.amb        = (float)c.get("amb", 0.24);
    P.ao         = (float)c.get("ao", 0.7);
    P.fog        = (float)c.get("fog", 0.055);
    P.glow       = (float)c.get("glow", 0.35);
    P.shadow     = c.get("shadow", 1) != 0 ? 1 : 0;
    P.aoOn       = 1;
    P.stepF      = (P.surface == 3) ? 0.5f : 0.7f;

    const Schema* sc = &SCHEMAS[0];
    for (int i = 0; i < NUM_SCHEMAS; i++)
        if (c.schema == SCHEMAS[i].id) { sc = &SCHEMAS[i]; break; }
    for (int k = 0; k < 3; k++) {
        P.pa[k] = sc->a[k]; P.pb[k] = sc->b[k];
        P.pc[k] = sc->c[k]; P.pd[k] = sc->d[k];
        P.bg1[k] = sc->bg1[k]; P.bg2[k] = sc->bg2[k];
    }

    float az = (float)c.get("sunAz", 0.9), el = (float)c.get("sunEl", 0.75);
    float sx = cosf(az) * cosf(el), sy = sinf(el) + 0.25f, sz = sinf(az) * cosf(el);
    float sl = sqrtf(sx * sx + sy * sy + sz * sz);
    if (sl < 1e-6f) sl = 1.0f;
    P.sun[0] = sx / sl; P.sun[1] = sy / sl; P.sun[2] = sz / sl;

    P.boundR  = P.stemH * 0.55f + P.petalLen + P.coreSz + P.leafSize * 0.8f + 0.35f;
    P.boundCy = P.stemH * 0.5f;
    return P;
}

// ------------------------------------------- auto-framed orbit camera
// theta/phi in radians, zoom 1.0 = the GUI's default framing.
// panX/panY/panZ shift the look-at point (and the eye with it).
static Camera buildCamera(const Params& P, float theta, float phi, float zoom,
                          float panX = 0.0f, float panY = 0.0f, float panZ = 0.0f) {
    float cy = P.stemH * 0.62f;
    float top = P.stemH + P.coreSz
              + fmaxf(0.0f, P.petalPitch) * P.petalLen
              + fmaxf(0.0f, P.petalCurl) * P.petalLen * P.petalLen * 0.55f + 0.25f;
    float dist = fmaxf(top - cy, cy) * 1.18f * 2.7f * zoom;

    float tx = panX, ty = cy + panY, tz = panZ;

    Camera C{};
    C.ox = tx + cosf(phi) * cosf(theta) * dist;
    C.oy = ty + sinf(phi) * dist;
    C.oz = tz + cosf(phi) * sinf(theta) * dist;

    float fx = tx - C.ox, fy = ty - C.oy, fz = tz - C.oz;
    float fl = sqrtf(fx * fx + fy * fy + fz * fz); if (fl < 1e-6f) fl = 1.0f;
    C.fx = fx / fl; C.fy = fy / fl; C.fz = fz / fl;

    float rx = -C.fz, rz = C.fx;
    float rl = sqrtf(rx * rx + rz * rz); if (rl < 1e-6f) rl = 1.0f;
    C.rx = rx / rl; C.ry = 0.0f; C.rz = rz / rl;

    C.ux = C.ry * C.fz - C.rz * C.fy;
    C.uy = C.rz * C.fx - C.rx * C.fz;
    C.uz = C.rx * C.fy - C.ry * C.fx;
    return C;
}

// Screen-space pan: convert a pixel drag into a world-space shift of the
// look-at point, scaled so the grab tracks the cursor at any zoom.
static void panDelta(const Params& P, float theta, float phi, float zoom,
                     float dxPix, float dyPix, int viewH,
                     float* panX, float* panY, float* panZ) {
    float cy = P.stemH * 0.62f;
    float top = P.stemH + P.coreSz
              + fmaxf(0.0f, P.petalPitch) * P.petalLen
              + fmaxf(0.0f, P.petalCurl) * P.petalLen * P.petalLen * 0.55f + 0.25f;
    float dist = fmaxf(top - cy, cy) * 1.18f * 2.7f * zoom;
    float k = dist / (1.35f * fmaxf((float)viewH, 1.0f)) * 2.0f;

    float rx = -sinf(theta), rz = cosf(theta);
    float fx = cosf(phi) * cosf(theta), fy = sinf(phi), fz = cosf(phi) * sinf(theta);
    float ux = rz * fy - 0.0f * fz;
    float uy = 0.0f * fx - rx * fy;
    float uz = rx * 0.0f - rz * fx;
    float ul = sqrtf(ux * ux + uy * uy + uz * uz); if (ul < 1e-6f) ul = 1.0f;

    *panX -= (rx * dxPix) * k + (ux / ul) * dyPix * k;
    *panY -= (uy / ul) * dyPix * k;
    *panZ -= (rz * dxPix) * k + (uz / ul) * dyPix * k;
}
