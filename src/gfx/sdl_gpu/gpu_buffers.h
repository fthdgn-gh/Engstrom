#pragma once

// The SDL GPU device's vertex and index buffers. Effects, decals and flares
// rebuild their meshes every frame, so making a buffer has to be cheap:
// - uploads made during a frame go into one command buffer through one
//   staging buffer, submitted just before the frame's own;
// - small buffers are recycled by size class: one freed during a frame can
//   be taken again from the next frame on, and its upload "cycles" it (SDL
//   gives it fresh memory while the GPU still reads the old).
// Outside a frame (loading) an upload is submitted at once.

#include <SDL3/SDL.h>

#include <cstddef>
#include <map>
#include <unordered_map>
#include <utility>
#include <vector>

namespace gfx {

class GpuBuffers {
public:
    explicit GpuBuffers(SDL_GPUDevice* device) : device_(device) {}
    GpuBuffers(const GpuBuffers&) = delete;
    GpuBuffers& operator=(const GpuBuffers&) = delete;

    // A buffer of `usage` holding `size` bytes of `data`.
    SDL_GPUBuffer* create(SDL_GPUBufferUsageFlags usage, const void* data, size_t size);
    // Gives a buffer from create() back.
    void release(SDL_GPUBuffer* buffer);

    // The frame's uploads: batched from beginFrame, submitted by submit()
    // (before the frame's command buffer).
    void beginFrame();
    void submit();

    // Releases everything; the GPU must be idle (before the device goes).
    void releaseAll();

    // `bytes` of staging memory submitted outside a frame (loading). Past
    // 64 MiB since the GPU was last idle, waits for it, so SDL frees what it
    // finished: a load of hundreds of textures and meshes keeps a bounded
    // amount in flight (a console's title heap is small; docs/port/ps5.md).
    void inFlight(size_t bytes);

private:
    void upload(SDL_GPUBuffer* buffer, const void* data, size_t size);
    SDL_GPUTransferBuffer* createStaging(size_t size);

    SDL_GPUDevice* device_;
    bool inFrame_ = false;
    SDL_GPUCommandBuffer* uploadCmd_ = nullptr;
    SDL_GPUCopyPass* copy_ = nullptr;
    SDL_GPUTransferBuffer* staging_ = nullptr;  // the frame's staging, filled from the start
    size_t stagingUsed_ = 0;
    std::vector<SDL_GPUTransferBuffer*> oversized_;  // uploads too big for it, released after submit
    size_t oversizedBytes_ = 0;
    size_t inFlight_ = 0;  // staging bytes submitted since the GPU was last idle

    // Recycled buffers: their (usage, size class); the free ones by class;
    // those freed this frame, free from the next.
    using Class = std::pair<SDL_GPUBufferUsageFlags, int>;
    std::unordered_map<SDL_GPUBuffer*, Class> pooled_;
    std::map<Class, std::vector<SDL_GPUBuffer*>> free_;
    std::vector<SDL_GPUBuffer*> freedThisFrame_;
};

} // namespace gfx
