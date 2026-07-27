#pragma once
#include "flower.cuh"

// Multi-GPU tiled render into an RGB8 host buffer (width*height*3).
// Rows are split across every visible CUDA device; each device walks its band
// in tiles so no single kernel launch runs long enough to trip a watchdog.
void renderImage(const Params& P, const Camera& C, const RenderCfg& R,
                 unsigned char* rgb, bool verbose);

// Persistent single-GPU buffer for interactive preview frames.
struct GpuFrame {
    int w = 0, h = 0;
    void* dev = nullptr;
    unsigned char* host = nullptr;
    void resize(int w, int h);
    void render(const Params& P, const Camera& C, const RenderCfg& R);
    void release();
};

int cudaDeviceCountSafe();
void printDevices();
