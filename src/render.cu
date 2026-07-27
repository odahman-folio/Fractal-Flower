// ============================================================================
// render.cu — the kernel and its schedulers.
//
// One thread per pixel, supersampling looped inside the thread. No BVH, no
// LOD: the fractal is re-evaluated at every sample point, which is exactly
// where the cost (and the detail) lives.
// ============================================================================
#include <cstdio>
#include <cstdlib>
#include <vector>
#include "render.h"

#define CUDA_CHECK(x) do {                                                    \
    cudaError_t err__ = (x);                                                  \
    if (err__ != cudaSuccess) {                                               \
        fprintf(stderr, "CUDA error %s at %s:%d\n",                           \
                cudaGetErrorString(err__), __FILE__, __LINE__);               \
        exit(1);                                                              \
    }                                                                         \
} while (0)

__global__ void marchKernel(unsigned char* out, int outPitchPx,
                            int tileX, int tileY, int tileW, int tileH,
                            Params P, Camera C, RenderCfg R) {
    int lx = blockIdx.x * blockDim.x + threadIdx.x;
    int ly = blockIdx.y * blockDim.y + threadIdx.y;
    if (lx >= tileW || ly >= tileH) return;

    int gx = tileX + lx;
    int gy = tileY + ly;
    if (gx >= R.width || gy >= R.height) return;

    float half = (float)R.height;
    float ss = (float)R.supersample;
    float acc[3] = { 0.0f, 0.0f, 0.0f };

    for (int sy = 0; sy < R.supersample; sy++) {
        for (int sx = 0; sx < R.supersample; sx++) {
            float fx = (float)gx + ((float)sx + 0.5f) / ss;
            float fy = (float)gy + ((float)sy + 0.5f) / ss;
            float vx = (fx - 0.5f * R.width) / half;
            float vy = -(fy - 0.5f * R.height) / half;
            float rgb[3];
            traceRay(P, C, R, vx, vy, R.steps, rgb);
            acc[0] += rgb[0]; acc[1] += rgb[1]; acc[2] += rgb[2];
        }
    }

    float inv = 1.0f / (ss * ss);
    size_t o = ((size_t)ly * outPitchPx + lx) * 3;
    out[o + 0] = (unsigned char)(255.0f * dclampf(acc[0] * inv, 0.0f, 1.0f) + 0.5f);
    out[o + 1] = (unsigned char)(255.0f * dclampf(acc[1] * inv, 0.0f, 1.0f) + 0.5f);
    out[o + 2] = (unsigned char)(255.0f * dclampf(acc[2] * inv, 0.0f, 1.0f) + 0.5f);
}

int cudaDeviceCountSafe() {
    int n = 0;
    if (cudaGetDeviceCount(&n) != cudaSuccess) return 0;
    return n;
}

void printDevices() {
    int n = cudaDeviceCountSafe();
    if (!n) { printf("no CUDA devices found\n"); return; }
    for (int i = 0; i < n; i++) {
        cudaDeviceProp p{};
        if (cudaGetDeviceProperties(&p, i) != cudaSuccess) continue;
        printf("  [%d] %s  sm_%d%d  %d SMs  %.1f GB\n",
               i, p.name, p.major, p.minor, p.multiProcessorCount,
               p.totalGlobalMem / 1073741824.0);
    }
}

// ------------------------------------------------------------- still render
void renderImage(const Params& P, const Camera& C, const RenderCfg& R,
                 unsigned char* rgb, bool verbose) {
    int devices = cudaDeviceCountSafe();
    if (devices < 1) { fprintf(stderr, "no CUDA device\n"); exit(1); }

    int tile = R.tile > 0 ? R.tile : 128;
    if (tile > R.width)  tile = R.width;
    if (tile > R.height) tile = R.height;

    // one horizontal band per device, rounded to tile height
    int bandRows = (R.height + devices - 1) / devices;
    bandRows = ((bandRows + tile - 1) / tile) * tile;

    struct Band { int dev, y0, y1; unsigned char* d; cudaStream_t s; };
    std::vector<Band> bands;
    for (int i = 0, y = 0; i < devices && y < R.height; i++, y += bandRows) {
        Band b;
        b.dev = i;
        b.y0 = y;
        b.y1 = (y + bandRows < R.height) ? y + bandRows : R.height;
        b.d = nullptr;
        bands.push_back(b);
    }

    size_t tileBytes = (size_t)tile * tile * 3;
    for (auto& b : bands) {
        CUDA_CHECK(cudaSetDevice(b.dev));
        CUDA_CHECK(cudaStreamCreate(&b.s));
        CUDA_CHECK(cudaMalloc((void**)&b.d, tileBytes));
    }

    int tilesX = (R.width + tile - 1) / tile;
    long long totalTiles = 0;
    for (auto& b : bands) totalTiles += (long long)tilesX * ((b.y1 - b.y0 + tile - 1) / tile);
    long long doneTiles = 0;

    std::vector<unsigned char> stage(tileBytes);
    dim3 block(16, 16);

    // Devices are walked in turn; each finishes its own band. Bands are
    // independent so this scales linearly with device count.
    for (auto& b : bands) {
        CUDA_CHECK(cudaSetDevice(b.dev));
        for (int ty = b.y0; ty < b.y1; ty += tile) {
            int th = (ty + tile <= b.y1) ? tile : (b.y1 - ty);
            for (int tx = 0; tx < R.width; tx += tile) {
                int tw = (tx + tile <= R.width) ? tile : (R.width - tx);
                dim3 grid((tw + block.x - 1) / block.x, (th + block.y - 1) / block.y);
                marchKernel<<<grid, block, 0, b.s>>>(b.d, tile, tx, ty, tw, th, P, C, R);
                CUDA_CHECK(cudaGetLastError());
                CUDA_CHECK(cudaMemcpyAsync(stage.data(), b.d, tileBytes,
                                           cudaMemcpyDeviceToHost, b.s));
                CUDA_CHECK(cudaStreamSynchronize(b.s));
                for (int r = 0; r < th; r++) {
                    memcpy(rgb + ((size_t)(ty + r) * R.width + tx) * 3,
                           stage.data() + (size_t)r * tile * 3,
                           (size_t)tw * 3);
                }
                doneTiles++;
                if (verbose && (doneTiles % 8 == 0 || doneTiles == totalTiles)) {
                    printf("\r  %lld / %lld tiles  (%.1f%%)   ",
                           doneTiles, totalTiles, 100.0 * doneTiles / totalTiles);
                    fflush(stdout);
                }
            }
        }
    }
    if (verbose) printf("\n");

    for (auto& b : bands) {
        CUDA_CHECK(cudaSetDevice(b.dev));
        cudaFree(b.d);
        cudaStreamDestroy(b.s);
    }
}

// --------------------------------------------------------- preview frames
void GpuFrame::resize(int nw, int nh) {
    if (nw == w && nh == h && dev) return;
    release();
    w = nw; h = nh;
    CUDA_CHECK(cudaMalloc(&dev, (size_t)w * h * 3));
    host = (unsigned char*)malloc((size_t)w * h * 3);
}

void GpuFrame::render(const Params& P, const Camera& C, const RenderCfg& R) {
    dim3 block(16, 16);
    dim3 grid((w + block.x - 1) / block.x, (h + block.y - 1) / block.y);
    marchKernel<<<grid, block>>>((unsigned char*)dev, w, 0, 0, w, h, P, C, R);
    CUDA_CHECK(cudaGetLastError());
    CUDA_CHECK(cudaMemcpy(host, dev, (size_t)w * h * 3, cudaMemcpyDeviceToHost));
}

void GpuFrame::release() {
    if (dev) { cudaFree(dev); dev = nullptr; }
    if (host) { free(host); host = nullptr; }
    w = h = 0;
}
