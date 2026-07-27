// ============================================================================
// flower.cuh — fractal flower scene, distance fields, shading.
//
// Direct port of the interactive renderer's scene function. Every part of the
// flower (stem, petals, leaves, core) is a fractal distance field clipped to a
// botanical envelope; in PURE mode the envelope is only a bounding sphere and
// the bloom IS the fractal.
//
// All of this is __device__ code: one thread per sub-pixel, brute force, no
// acceleration structures — same philosophy as the original ray_marcher.cu.
// ============================================================================
#pragma once
#include <cuda_runtime.h>
#include <math.h>

// ---------------------------------------------------------------- parameters
// POD, passed to the kernel by value. Field names match the GUI's config JSON.
struct Params {
    // per part: index 0 = stem, 1 = petal, 2 = leaf, 3 = core
    int   type[4];      // 0 smooth, 1 mandelbulb, 2 julia3d, 3 menger,
                        // 4 sierpinski, 5 mandelbox, 6 apollonian, 7 kleinian
    int   iter[4];
    float det[4];       // detail: fractal-space scale of the part
    float prm[4];       // per-fractal shape parameter (power / fold / scale)
    float hue[4];       // palette ramp offset

    float stemH, stemR, sway;
    float petalCount, petalLen, petalW, petalCurl, petalPitch;
    int   leafCount;
    float leafSize, leafDroop;
    float coreSz;

    float relief;       // displacement amplitude (surface == 0)
    int   surface;      // 0 deform, 1 boundary, 2 pure, 3 level set
    float tau;          // level-set threshold

    float shift, spread, sat;
    float amb, ao, fog, glow;
    int   shadow, aoOn;

    // cosine palette (Inigo Quilez form) + sky gradient
    float pa[3], pb[3], pc[3], pd[3], bg1[3], bg2[3];

    float sun[3];       // normalised
    float stepF;        // march step fraction
    float boundR, boundCy;
};

struct Camera {
    float ox, oy, oz;               // eye
    float fx, fy, fz;               // forward
    float rx, ry, rz;               // right
    float ux, uy, uz;               // up
};

struct RenderCfg {
    int width, height;
    int steps;
    int supersample;
    int tile;           // tile edge in px; keeps each kernel launch short so
                        // Windows' display watchdog (TDR) never trips
};

// Scratch carried through the distance evaluation: which part was hit and the
// fractal's orbit-trap value (drives colour).
struct Ctx { float trap; int id; };

#define DEV static __device__ __forceinline__

DEV float dclampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
DEV float dfract(float v)  { return v - floorf(v); }
DEV float dmax3(float a, float b, float c) { return fmaxf(a, fmaxf(b, c)); }

// ------------------------------------------------------------------ fractals
// Each returns a distance estimate and writes an orbit trap into c->trap.

DEV float deBulb(float px, float py, float pz, int n, float power,
                 bool julia, float cx, float cy, float cz, Ctx* c) {
    float zx = px, zy = py, zz = pz, dr = 1.0f;
    float r = sqrtf(px * px + py * py + pz * pz), m = 1e9f;
    int it = n; bool esc = false;
    for (int i = 0; i < n; i++) {
        r = sqrtf(zx * zx + zy * zy + zz * zz);
        if (r > 2.6f) { it = i; esc = true; break; }
        if (r < m) m = r;
        float th = acosf(dclampf(zz / fmaxf(r, 1e-6f), -1.0f, 1.0f));
        float ph = atan2f(zy, zx);
        dr = powf(r, power - 1.0f) * power * dr + 1.0f;
        float zr = powf(r, power);
        th *= power; ph *= power;
        float st = sinf(th);
        zx = zr * st * cosf(ph);
        zy = zr * st * sinf(ph);
        zz = zr * cosf(th);
        if (julia) { zx += cx; zy += cy; zz += cz; }
        else       { zx += px; zy += py; zz += pz; }
    }
    c->trap = esc
        ? dclampf((it + 1.0f - logf(fmaxf(r / 2.6f, 1.0001f)) / 1.5f) / n, 0.0f, 1.0f)
        : 0.82f + 0.18f * fminf(m, 1.0f);
    return 0.5f * logf(fmaxf(r, 1.0001f)) * r / fmaxf(dr, 1e-6f);
}

DEV float deMenger(float px, float py, float pz, int n, Ctx* c) {
    float qx = fabsf(px) - 1.0f, qy = fabsf(py) - 1.0f, qz = fabsf(pz) - 1.0f;
    float mx = fmaxf(qx, 0.0f), my = fmaxf(qy, 0.0f), mz = fmaxf(qz, 0.0f);
    float d = sqrtf(mx * mx + my * my + mz * mz) + fminf(dmax3(qx, qy, qz), 0.0f);
    float s = 1.0f, trap = 0.1f;
    for (int i = 0; i < n; i++) {
        float ax = px * s, ay = py * s, az = pz * s;
        ax = ax - 2.0f * floorf(ax / 2.0f) - 1.0f;
        ay = ay - 2.0f * floorf(ay / 2.0f) - 1.0f;
        az = az - 2.0f * floorf(az / 2.0f) - 1.0f;
        s *= 3.0f;
        float rx = fabsf(1.0f - 3.0f * fabsf(ax));
        float ry = fabsf(1.0f - 3.0f * fabsf(ay));
        float rz = fabsf(1.0f - 3.0f * fabsf(az));
        float da = fmaxf(rx, ry), db = fmaxf(ry, rz), dc = fmaxf(rz, rx);
        float cc = (fminf(da, fminf(db, dc)) - 1.0f) / s;
        if (cc > d) { d = cc; trap = i / (float)n + 0.15f; }
    }
    c->trap = dclampf(trap, 0.0f, 1.0f);
    return d;
}

DEV float deSierp(float px, float py, float pz, int n, float prm, Ctx* c) {
    float sc = dclampf(prm * 0.28f + 1.3f, 1.4f, 2.6f);
    float x = px, y = py, z = pz, acc = 0.0f, t;
    for (int i = 0; i < n; i++) {
        if (x + y < 0.0f) { t = -y; y = -x; x = t; }
        if (x + z < 0.0f) { t = -z; z = -x; x = t; }
        if (y + z < 0.0f) { t = -z; z = -y; y = t; }
        x = x * sc - (sc - 1.0f);
        y = y * sc - (sc - 1.0f);
        z = z * sc - (sc - 1.0f);
        acc += sqrtf(x * x + y * y + z * z) * 0.05f;
    }
    c->trap = dfract(acc);
    return sqrtf(x * x + y * y + z * z) * powf(sc, -(float)n);
}

DEV float deBox(float px, float py, float pz, int n, float prm, Ctx* c) {
    float S = -dclampf(prm * 0.3f + 1.2f, 1.4f, 3.2f);
    float x = px, y = py, z = pz, dr = 1.0f, m = 1e9f;
    int esc = n; bool hit = false;
    for (int i = 0; i < n; i++) {
        if (!hit && x * x + y * y + z * z > 25.0f) { esc = i; hit = true; }
        x = dclampf(x, -1.0f, 1.0f) * 2.0f - x;
        y = dclampf(y, -1.0f, 1.0f) * 2.0f - y;
        z = dclampf(z, -1.0f, 1.0f) * 2.0f - z;
        float r2 = dclampf(x * x + y * y + z * z, 0.02f, 8.0f);
        if (r2 < m) m = r2;
        float k = dclampf(1.0f / r2, 0.25f, 4.0f);
        x *= k; y *= k; z *= k; dr *= k;
        x = x * S + px; y = y * S + py; z = z * S + pz;
        dr = dr * fabsf(S) + 1.0f;
    }
    c->trap = hit ? dclampf(esc / (float)n, 0.0f, 1.0f)
                  : dclampf(0.6f + 0.4f * sqrtf(m), 0.0f, 1.0f);
    return sqrtf(x * x + y * y + z * z) / fmaxf(fabsf(dr), 1e-6f);
}

DEV float deApollo(float px, float py, float pz, int n, float prm, Ctx* c) {
    float k0 = dclampf(prm * 0.18f + 0.9f, 0.9f, 1.6f);
    float x = px, y = py, z = pz, s = 1.0f, m = 1e9f;
    for (int i = 0; i < n; i++) {
        x = -1.0f + 2.0f * dfract(0.5f * x + 0.5f);
        y = -1.0f + 2.0f * dfract(0.5f * y + 0.5f);
        z = -1.0f + 2.0f * dfract(0.5f * z + 0.5f);
        float r2 = dclampf(x * x + y * y + z * z, 0.08f, 4.0f);
        if (r2 < m) m = r2;
        float k = k0 / r2;
        x *= k; y *= k; z *= k; s *= k;
    }
    c->trap = dclampf(sqrtf(m) / 1.4f, 0.0f, 1.0f);
    return 0.25f * fabsf(y) / s;
}

DEV float deKlein(float px, float py, float pz, int n, float prm, Ctx* c) {
    float f = dclampf(prm * 0.16f + 0.8f, 0.7f, 1.6f);
    float cx = 0.9f * f, cy = 0.9f * f, cz = 1.25f * f;
    float x = px, y = py, z = pz, s = 1.0f, m = 1e9f;
    for (int i = 0; i < n; i++) {
        x = 2.0f * dclampf(x, -cx, cx) - x;
        y = 2.0f * dclampf(y, -cy, cy) - y;
        z = 2.0f * dclampf(z, -cz, cz) - z;
        float r2 = dclampf(x * x + y * y + z * z, 0.1f, 4.0f);
        if (r2 < m) m = r2;
        float k = fmaxf(1.0f / r2, 1.0f);
        x *= k; y *= k; z *= k; s *= k;
    }
    c->trap = dclampf(sqrtf(m) / 1.4f, 0.0f, 1.0f);
    return fabsf(y) / s * 0.9f;
}

DEV float fracDE(int t, float x, float y, float z, int n, float prm, Ctx* c) {
    switch (t) {
        case 1: return deBulb(x, y, z, n, fmaxf(prm, 2.0f), false, 0, 0, 0, c);
        case 2: return deBulb(x, y, z, n, fmaxf(prm, 2.0f), true, -0.42f, 0.6f, 0.18f, c);
        case 3: return deMenger(x, y, z, n, c);
        case 4: return deSierp(x, y, z, n, prm, c);
        case 5: return deBox(x, y, z, n, prm, c);
        case 6: return deApollo(x, y, z, n, prm, c);
        case 7: return deKlein(x, y, z, n, prm, c);
    }
    c->trap = 0.0f;
    return -1e4f;
}

// ------------------------------------------------------------ surface modes
// surface 0 (deform): the envelope is the surface; the fractal's escape field
//   displaces its skin. ax..az are anisotropically normalised to the part box.
// surface 1 (boundary) / 2 (pure) / 3 (level set): the envelope only CLIPS —
//   every visible surface is genuine fractal boundary. hx..hz are local world
//   coords, hs the half extent.
DEV float surfEval(const Params& P, float env, int t,
                   float ax, float ay, float az,
                   float hx, float hy, float hz, float hs,
                   float det, float amp, int n, float prm, Ctx* c) {
    if (t == 0) {
        c->trap = dclampf((ax * ax + ay * ay + az * az) * 0.4f, 0.0f, 1.0f);
        return env;
    }
    if (P.surface == 0) {
        if (env > amp + 0.07f) { c->trap = 0.5f; return env - amp; }
        fracDE(t, ax * det, ay * det, az * det, n, prm, c);
        return env - amp * (c->trap - 0.12f);
    }
    if (env > 0.14f) { c->trap = 0.5f; return env; }
    float S = det / hs;
    if (P.surface == 3) {
        fracDE(t, hx * S, hy * S, hz * S, n, prm, c);
        return fmaxf(env, (P.tau - c->trap) * (0.3f / S));
    }
    float f = fracDE(t, hx * S, hy * S, hz * S, n, prm, c);
    return fmaxf(env, f / S - 0.003f);
}

// -------------------------------------------------------------------- scene
DEV float sceneMap(const Params& P, float x, float y, float z, Ctx* c) {
    float best = 1e9f, tr = 0.0f, d;
    int id = 0;
    float fat = (P.surface == 0) ? 1.0f : ((P.surface == 3) ? 1.5f : 2.8f);

    float hx = sinf(P.stemH * 1.1f) * P.sway;
    float hy = P.stemH;
    float hz = cosf(P.stemH * 0.8f) * P.sway * 0.6f;
    float qx = x - hx, qy = y - hy, qz = z - hz;

    // ---- stem: a column of fractal, repeating along its length
    {
        float sx = x - sinf(y * 1.1f) * P.sway;
        float sz = z - cosf(y * 0.8f) * P.sway * 0.6f;
        float rad = fmaxf(P.stemR, 0.02f);
        float rr = P.stemR * (1.0f - 0.32f * dclampf(y / fmaxf(P.stemH, 0.01f), 0.0f, 1.0f))
                 * ((P.surface == 2) ? 2.2f : 1.0f);
        float ds = fmaxf(sqrtf(sx * sx + sz * sz) - rr,
                         fabsf(y - P.stemH * 0.5f) - P.stemH * 0.5f);
        float ampS = P.stemR * 0.8f * P.relief;
        if (ds < best + ampS) {
            float per = rad * ((P.surface == 0) ? 3.0f : 1.5f);
            float ty = y / per + 1.0f;
            ty = ty - 2.0f * floorf(ty / 2.0f) - 1.0f;
            d = surfEval(P, ds, P.type[0], sx / rad, ty, sz / rad,
                         sx, ty * per, sz, rad * 1.5f,
                         P.det[0], ampS, P.iter[0], P.prm[0], c);
            if (d < best) { best = d; id = 0; tr = c->trap; }
        }
    }

    if (P.surface != 2) {
        // ---- leaves on a golden-angle spiral
        for (int i = 0; i < P.leafCount; i++) {
            float tt = (i + 1.0f) / (P.leafCount + 1.0f);
            float lh = P.stemH * (0.14f + 0.62f * tt);
            float ang = -(i * 2.399963f + 0.4f);
            float ox = x - sinf(lh * 1.1f) * P.sway;
            float oz = z - cosf(lh * 0.8f) * P.sway * 0.6f;
            float ca = cosf(ang), sa = sinf(ang);
            float lx = ox * ca - oz * sa;
            float lz = ox * sa + oz * ca;
            float ly = y - lh;
            ly += P.leafDroop * lx * lx * 0.9f;
            float sz2 = P.leafSize * (1.0f - 0.12f * i);
            float ul = dclampf(lx / sz2, 0.0f, 1.0f);
            float pl = powf(sinf(3.14159265f * powf(ul, 0.8f)), 0.8f);
            float lw = sz2 * 0.26f * pl + 0.004f;
            float lt = sz2 * 0.09f * fat * pl + 0.004f;
            float dl = fmaxf(fmaxf(fabsf(lz) - lw, fabsf(ly) - lt),
                             fmaxf(lx - sz2, -lx + 0.01f));
            float ampL = sz2 * 0.1f * P.relief;
            if (dl < best + ampL) {
                d = surfEval(P, dl, P.type[2],
                             (lx - sz2 * 0.5f) / (sz2 * 0.5f),
                             ly / (sz2 * 0.07f), lz / (sz2 * 0.26f),
                             lx - sz2 * 0.5f, ly, lz, sz2 * 0.5f,
                             P.det[2], ampL, P.iter[2], P.prm[2], c);
                if (d < best) { best = d; id = 2; tr = c->trap; }
            }
        }

        // ---- core
        float csz = fmaxf(P.coreSz, 0.03f);
        float dc = sqrtf(qx * qx + qy * qy + qz * qz) - P.coreSz;
        float ampC = P.coreSz * 0.4f * P.relief;
        if (dc < best + ampC) {
            d = surfEval(P, dc, P.type[3], qx / csz, qy / csz, qz / csz,
                         qx, qy, qz, csz, P.det[3], ampC, P.iter[3], P.prm[3], c);
            if (d < best) { best = d; id = 3; tr = c->trap; }
        }
    }

    // ---- petals: n-fold polar fold around the head
    float sector = 6.283185307f / fmaxf(P.petalCount, 1.0f);
    float a = atan2f(qz, qx);
    float sid = rintf(a / sector);
    float ca2 = cosf(-sid * sector), sa2 = sinf(-sid * sector);
    float px2 = qx * ca2 - qz * sa2;
    float pz2 = qx * sa2 + qz * ca2;

    if (P.surface == 2) {
        // pure: no petal envelope at all — the bloom IS the fractal, clipped
        // only by a sphere, its symmetry coming from the polar fold above
        float br = P.petalLen * 1.05f;
        float dpu = sqrtf(px2 * px2 + qy * qy + pz2 * pz2) - br;
        if (dpu < best + 0.14f) {
            float pyy = qy - P.petalPitch * px2 - P.petalCurl * px2 * px2 * 0.55f;
            d = surfEval(P, dpu, P.type[1], px2 / br, pyy / br, pz2 / br,
                         px2, pyy, pz2, br * 0.72f,
                         P.det[1], 0.0f, P.iter[1], P.prm[1], c);
            if (d < best) { best = d; id = 1; tr = c->trap; }
        }
    } else {
        float u = px2;
        float centre = u * P.petalPitch + P.petalCurl * u * u * 0.55f;
        float yy = qy - centre;
        float upp = dclampf(u / P.petalLen, 0.0f, 1.0f);
        float prof = powf(sinf(3.14159265f * powf(upp, 0.72f)), 0.72f);
        float pwid = P.petalW * 0.5f * prof + 0.004f;
        float pthk = P.petalW * 0.16f * fat * prof + 0.004f;
        float dp = fmaxf(fmaxf(fabsf(pz2) - pwid, fabsf(yy) - pthk),
                         fmaxf(u - P.petalLen, -u + 0.015f));
        float ampP = P.petalW * 0.2f * P.relief;
        if (dp < best + ampP) {
            d = surfEval(P, dp, P.type[1],
                         (u - P.petalLen * 0.5f) / (P.petalLen * 0.5f),
                         yy / (P.petalW * 0.16f), pz2 / (P.petalW * 0.5f),
                         u - P.petalLen * 0.5f, yy, pz2, P.petalLen * 0.5f,
                         P.det[1], ampP, P.iter[1], P.prm[1], c);
            if (d < best) { best = d; id = 1; tr = c->trap; }
        }
    }

    c->id = id;
    c->trap = tr;
    return best;
}

// ------------------------------------------------------------------ palette
DEV void palette(const Params& P, float t, float* out) {
    float r = P.pa[0] + P.pb[0] * cosf(6.28318f * (P.pc[0] * t + P.pd[0]));
    float g = P.pa[1] + P.pb[1] * cosf(6.28318f * (P.pc[1] * t + P.pd[1]));
    float b = P.pa[2] + P.pb[2] * cosf(6.28318f * (P.pc[2] * t + P.pd[2]));
    float lum = 0.299f * r + 0.587f * g + 0.114f * b;
    out[0] = fmaxf(lum + (r - lum) * P.sat, 0.0f);
    out[1] = fmaxf(lum + (g - lum) * P.sat, 0.0f);
    out[2] = fmaxf(lum + (b - lum) * P.sat, 0.0f);
}

DEV float shadowRay(const Params& P, float x, float y, float z, Ctx* c) {
    if (!P.shadow) return 1.0f;
    float res = 1.0f, t = 0.04f;
    for (int i = 0; i < 12; i++) {
        float d = sceneMap(P, x + P.sun[0] * t, y + P.sun[1] * t, z + P.sun[2] * t, c);
        float v = 12.0f * d / t;
        if (v < res) res = v;
        if (res < 0.04f || t > 4.5f) break;
        t += dclampf(d, 0.02f, 0.35f);
    }
    return dclampf(res, 0.0f, 1.0f);
}

DEV float aoAt(const Params& P, float x, float y, float z,
               float nx, float ny, float nz, Ctx* c) {
    if (!P.aoOn) return 1.0f;
    float s = 0.0f, w = 1.0f;
    for (int i = 1; i <= 3; i++) {
        float h = 0.02f * i * i;
        float d = sceneMap(P, x + nx * h, y + ny * h, z + nz * h, c);
        s += w * (h - d);
        w *= 0.6f;
    }
    return dclampf(1.0f - 2.2f * s, 0.0f, 1.0f);
}

// ------------------------------------------------------------------- shading
// Marches one ray and returns linear-ish tone-mapped RGB (0..1) plus vignette.
DEV void traceRay(const Params& P, const Camera& C, const RenderCfg& R,
                  float vx, float vy, int maxSteps, float* rgb) {
    float dx = C.fx * 1.35f + C.rx * vx + C.ux * vy;
    float dy = C.fy * 1.35f + C.ry * vx + C.uy * vy;
    float dz = C.fz * 1.35f + C.rz * vx + C.uz * vy;
    float dl = fmaxf(sqrtf(dx * dx + dy * dy + dz * dz), 1e-6f);
    dx /= dl; dy /= dl; dz /= dl;

    // sky
    float sm = dclampf((dy + 0.5f) / 1.2f, 0.0f, 1.0f);
    sm = sm * sm * (3.0f - 2.0f * sm);
    float sunDot = fmaxf(dx * P.sun[0] + dy * P.sun[1] + dz * P.sun[2], 0.0f);
    float sg = powf(sunDot, 12.0f) * 1.6f;
    float cr = P.bg1[0] + (P.bg2[0] - P.bg1[0]) * sm + P.bg2[0] * sg;
    float cg = P.bg1[1] + (P.bg2[1] - P.bg1[1]) * sm + P.bg2[1] * sg;
    float cb = P.bg1[2] + (P.bg2[2] - P.bg1[2]) * sm + P.bg2[2] * sg;
    float skr = cr, skg = cg, skb = cb;

    Ctx c; c.trap = 0.0f; c.id = 0;
    float glow = 0.0f;

    // bounding sphere
    float ocx = C.ox, ocy = C.oy - P.boundCy, ocz = C.oz;
    float bb = ocx * dx + ocy * dy + ocz * dz;
    float cc = ocx * ocx + ocy * ocy + ocz * ocz - P.boundR * P.boundR;
    float disc = bb * bb - cc;
    if (disc > 0.0f) {
        float sq = sqrtf(disc);
        float tEnter = -bb - sq, tExit = -bb + sq;
        if (tExit > 0.0f) {
            float t = fmaxf(tEnter, 0.02f);
            for (int i = 0; i < maxSteps; i++) {
                if (t > tExit) break;
                float px = C.ox + dx * t, py = C.oy + dy * t, pz = C.oz + dz * t;
                float d = sceneMap(P, px, py, pz, &c);
                if (d < 0.0016f * t + 0.0012f) {
                    float tr = c.trap; int pid = c.id;
                    float e = 0.0014f + 0.0018f * t;
                    float nx = sceneMap(P, px + e, py, pz, &c) - sceneMap(P, px - e, py, pz, &c);
                    float ny = sceneMap(P, px, py + e, pz, &c) - sceneMap(P, px, py - e, pz, &c);
                    float nz = sceneMap(P, px, py, pz + e, &c) - sceneMap(P, px, py, pz - e, &c);
                    float nl = fmaxf(sqrtf(nx * nx + ny * ny + nz * nz), 1e-9f);
                    nx /= nl; ny /= nl; nz /= nl;

                    float alb[3];
                    palette(P, P.shift + P.hue[pid] + tr * P.spread, alb);
                    float aoV = 1.0f + (aoAt(P, px, py, pz, nx, ny, nz, &c) - 1.0f)
                              * dclampf(P.ao, 0.0f, 1.4f);
                    float dif = fmaxf(nx * P.sun[0] + ny * P.sun[1] + nz * P.sun[2], 0.0f);
                    float sh = shadowRay(P, px, py, pz, &c);

                    float vdx = C.ox - px, vdy = C.oy - py, vdz = C.oz - pz;
                    float vl = fmaxf(sqrtf(vdx * vdx + vdy * vdy + vdz * vdz), 1e-9f);
                    vdx /= vl; vdy /= vl; vdz /= vl;
                    float hvx = P.sun[0] + vdx, hvy = P.sun[1] + vdy, hvz = P.sun[2] + vdz;
                    float hl = fmaxf(sqrtf(hvx * hvx + hvy * hvy + hvz * hvz), 1e-9f);
                    float spec = powf(fmaxf((nx * hvx + ny * hvy + nz * hvz) / hl, 0.0f), 42.0f)
                               * sh * 0.5f;
                    float fres = powf(1.0f - fmaxf(nx * vdx + ny * vdy + nz * vdz, 0.0f), 4.0f) * 0.35f;
                    float amb = P.amb * aoV * (0.85f + 0.15f * ny);
                    float kd = dif * sh * 1.15f;

                    cr = alb[0] * amb + alb[0] * kd * 1.00f + spec * 1.00f + alb[0] * fres;
                    cg = alb[1] * amb + alb[1] * kd * 0.94f + spec * 0.94f + alb[1] * fres;
                    cb = alb[2] * amb + alb[2] * kd * 0.84f + spec * 0.84f + alb[2] * fres;

                    float fg = expf(-P.fog * t * t * 0.18f);
                    cr = skr + (cr - skr) * fg;
                    cg = skg + (cg - skg) * fg;
                    cb = skb + (cb - skb) * fg;
                    break;
                }
                glow += P.glow * 0.003f * expf(-d * 26.0f);
                t += fmaxf(d * P.stepF, 0.0016f);
            }
        }
    }

    if (glow > 0.0f) {
        float gcol[3];
        palette(P, P.shift + 0.45f, gcol);
        cr += gcol[0] * glow; cg += gcol[1] * glow; cb += gcol[2] * glow;
    }

    // Reinhard tone map + vignette (matches the interactive renderer)
    cr = cr / (cr + 0.72f);
    cg = cg / (cg + 0.72f);
    cb = cb / (cb + 0.72f);
    float vig = 1.0f - 0.22f * (vx * vx + vy * vy);
    rgb[0] = powf(dclampf(cr, 0.0f, 1.0f), 0.4545f) * vig;
    rgb[1] = powf(dclampf(cg, 0.0f, 1.0f), 0.4545f) * vig;
    rgb[2] = powf(dclampf(cb, 0.0f, 1.0f), 0.4545f) * vig;
}
