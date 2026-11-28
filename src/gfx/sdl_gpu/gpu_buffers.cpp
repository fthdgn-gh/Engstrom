#include "gfx/sdl_gpu/gpu_buffers.h"

#include <cstdint>
#include <stdexcept>
#include <string>

namespace gfx {

namespace {

constexpr int kSmallestClass = 8;           // 256 bytes
constexpr size_t kLargestPooled = 1 << 20;  // bigger buffers (the track's) are made and released as they come
// A frame's uploads go through one staging buffer, more through their own;
// a load waits for the GPU once this much staging is in flight. SDL keeps
// every copy a staging buffer is cycled to, so on the PS Vita, where staging
// is the main memory everything else needs, both are small (a load of 8 MiB
// steps kept 13 copies, 104 MiB, and ran out).
#ifdef __vita__
constexpr size_t kStagingSize = 1 << 20;
constexpr size_t kMaxInFlight = 8 << 20;
#else
constexpr size_t kStagingSize = 8 << 20;
constexpr size_t kMaxInFlight = 64 << 20;
#endif
constexpr size_t kStagingAlign = 16;

int sizeClass(size_t size) {
    int c = kSmallestClass;
    while ((size_t(1) << c) < size) ++c;
    return c;
}

[[noreturn]] void fail(const char* what) {
    throw std::runtime_error(std::string(what) + ": " + SDL_GetError());
}

} // namespace

SDL_GPUTransferBuffer* GpuBuffers::createStaging(size_t size) {
    SDL_GPUTransferBufferCreateInfo info{};
    info.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    info.size = Uint32(size);
    SDL_GPUTransferBuffer* staging = SDL_CreateGPUTransferBuffer(device_, &info);
    if (!staging) fail("SDL_CreateGPUTransferBuffer");
    return staging;
}

SDL_GPUBuffer* GpuBuffers::create(SDL_GPUBufferUsageFlags usage, const void* data, size_t size) {
    SDL_GPUBuffer* buffer = nullptr;
    size_t capacity = size;
    Class cls{usage, 0};
    const bool pooled = size <= kLargestPooled;
    if (pooled) {
        cls.second = sizeClass(size);
        capacity = size_t(1) << cls.second;
        auto it = free_.find(cls);
        if (it != free_.end() && !it->second.empty()) {
            buffer = it->second.back();
            it->second.pop_back();
        }
    }
    if (!buffer) {
        SDL_GPUBufferCreateInfo info{};
        info.usage = usage;
        info.size = Uint32(capacity);
        buffer = SDL_CreateGPUBuffer(device_, &info);
        if (!buffer) fail("SDL_CreateGPUBuffer");
        if (pooled) pooled_[buffer] = cls;
    }
    upload(buffer, data, size);
    return buffer;
}

void GpuBuffers::release(SDL_GPUBuffer* buffer) {
    if (!buffer) return;
    if (pooled_.count(buffer)) {
        freedThisFrame_.push_back(buffer);
    } else {
        SDL_ReleaseGPUBuffer(device_, buffer);
    }
}

void GpuBuffers::upload(SDL_GPUBuffer* buffer, const void* data, size_t size) {
    if (size == 0) return;
    if (!copy_) {
        uploadCmd_ = SDL_AcquireGPUCommandBuffer(device_);
        if (!uploadCmd_) fail("SDL_AcquireGPUCommandBuffer");
        copy_ = SDL_BeginGPUCopyPass(uploadCmd_);
    }
    SDL_GPUTransferBufferLocation src{};
    if (stagingUsed_ + size <= kStagingSize) {
        if (!staging_) staging_ = createStaging(kStagingSize);
        // The first write of a batch cycles the staging buffer: the GPU may
        // still be reading the last batch from it.
        auto* mapped = static_cast<uint8_t*>(SDL_MapGPUTransferBuffer(device_, staging_, stagingUsed_ == 0));
        if (!mapped) fail("SDL_MapGPUTransferBuffer");
        SDL_memcpy(mapped + stagingUsed_, data, size);
        SDL_UnmapGPUTransferBuffer(device_, staging_);
        src = {staging_, Uint32(stagingUsed_)};
        stagingUsed_ += (size + kStagingAlign - 1) / kStagingAlign * kStagingAlign;
    } else {
        SDL_GPUTransferBuffer* own = createStaging(size);
        SDL_memcpy(SDL_MapGPUTransferBuffer(device_, own, false), data, size);
        SDL_UnmapGPUTransferBuffer(device_, own);
        oversized_.push_back(own);
        oversizedBytes_ += size;
        src = {own, 0};
    }
    SDL_GPUBufferRegion dst{buffer, 0, Uint32(size)};
    SDL_UploadToGPUBuffer(copy_, &src, &dst, true);
    if (!inFrame_) submit();  // loading: at once
}

void GpuBuffers::beginFrame() {
    submit();  // anything left from outside a frame
    inFrame_ = true;
}

void GpuBuffers::submit() {
    // Loading: this submission's staging (the staging buffer is cycled to
    // fresh memory by the next upload) counts toward what is in flight.
    const size_t staged = (stagingUsed_ > 0 ? kStagingSize : 0) + oversizedBytes_;
    const bool loading = copy_ && !inFrame_;
    if (copy_) {
        SDL_EndGPUCopyPass(copy_);
        SDL_SubmitGPUCommandBuffer(uploadCmd_);
        copy_ = nullptr;
        uploadCmd_ = nullptr;
    }
    stagingUsed_ = 0;
    for (SDL_GPUTransferBuffer* t : oversized_) SDL_ReleaseGPUTransferBuffer(device_, t);
    oversized_.clear();
    oversizedBytes_ = 0;
    if (loading) inFlight(staged);
    // Buffers freed in this frame may have been drawn from in it: free for
    // the next one, whose uploads come after this frame's draws.
    for (SDL_GPUBuffer* b : freedThisFrame_) free_[pooled_.at(b)].push_back(b);
    freedThisFrame_.clear();
    inFrame_ = false;
}

void GpuBuffers::inFlight(size_t bytes) {
    inFlight_ += bytes;
    if (inFlight_ < kMaxInFlight) return;
    SDL_WaitForGPUIdle(device_);
    inFlight_ = 0;
}

void GpuBuffers::releaseAll() {
    submit();
    for (auto& [cls, buffers] : free_) {
        for (SDL_GPUBuffer* b : buffers) SDL_ReleaseGPUBuffer(device_, b);
    }
    free_.clear();
    pooled_.clear();
    if (staging_) SDL_ReleaseGPUTransferBuffer(device_, staging_);
    staging_ = nullptr;
}

} // namespace gfx
