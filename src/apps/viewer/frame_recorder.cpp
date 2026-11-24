#include "frame_recorder.h"

#include "core/log.h"
#include "core/png.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <stdexcept>

namespace viewer {

namespace {

constexpr size_t kMaxQueued = 12;  // frames waiting for a writer (about 8 MB each at 1080p)
constexpr int kCompression = 1;    // zlib's fastest: a 720p frame in tens of milliseconds

std::string numbered(const char* prefix, int n, int digits) {
    char buf[64];
    std::snprintf(buf, sizeof buf, "%s_%0*d.png", prefix, digits, n);
    return buf;
}

} // namespace

FrameRecorder::FrameRecorder(std::string folder, float framesPerSecond)
    : folder_(std::move(folder)), interval_(framesPerSecond > 0.0f ? 1.0f / framesPerSecond : 0.0f) {
    std::error_code error;
    std::filesystem::create_directories(folder_, error);
    if (error) throw std::runtime_error("cannot create " + folder_ + ": " + error.message());
    const std::string csv = (std::filesystem::path(folder_) / "frames.csv").string();
    const bool exists = std::filesystem::exists(csv);
    csv_.open(csv, std::ios::app);
    if (!csv_) throw std::runtime_error("cannot write " + csv);
    if (!exists)
        csv_ << "file,time_s,simulated_s,x_cm,y_cm,z_cm,speed_kmh,camera_yaw_deg,camera_pitch_deg,camera_distance_cm\n";
    // Continue numbering after what an earlier run left in the folder.
    while (std::filesystem::exists(std::filesystem::path(folder_) / numbered("frame", frames_ + 1, 5))) ++frames_;
    while (std::filesystem::exists(std::filesystem::path(folder_) / numbered("shot", shots_ + 1, 3))) ++shots_;
    // Up to four writers, leaving cores for the game.
    const unsigned cores = std::thread::hardware_concurrency();
    const unsigned writers = interval_ > 0.0f ? std::clamp(cores / 2, 1u, 4u) : 1u;
    for (unsigned i = 0; i < writers; ++i) writers_.emplace_back([this] { run(); });
    if (interval_ > 0.0f) {
        core::logInfo("recording " + std::to_string(int(framesPerSecond + 0.5f)) + " frames a second to " + folder_);
    }
}

FrameRecorder::~FrameRecorder() {
    {
        std::lock_guard<std::mutex> lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    for (std::thread& t : writers_) t.join();
    if (frames_ > 0) {
        core::logInfo("recorded " + std::to_string(frames_) + " frames in " + folder_ +
                      (dropped_ ? " (" + std::to_string(dropped_) + " dropped: the disk could not keep up)" : "") +
                      "; as a video: ffmpeg -framerate " + std::to_string(int(1.0f / interval_ + 0.5f)) + " -i \"" +
                      (std::filesystem::path(folder_) / "frame_%05d.png").string() + "\" -pix_fmt yuv420p video.mp4");
    }
}

bool FrameRecorder::due(float seconds) {
    if (interval_ <= 0.0f) return false;
    untilNext_ -= seconds;
    if (untilNext_ > 0.0f) return false;
    untilNext_ += interval_;
    if (untilNext_ < 0.0f) untilNext_ = interval_;  // a long stall: do not try to catch up
    return true;
}

void FrameRecorder::save(gfx::Image image, const Info& info, bool shot) {
    Job job;
    job.name = shot ? numbered("shot", ++shots_, 3) : numbered("frame", frames_ + 1, 5);
    char line[256];
    std::snprintf(line, sizeof line, "%s,%.3f,%.3f,%.0f,%.0f,%.0f,%.1f,%.2f,%.2f,%.0f\n", job.name.c_str(), info.time,
                  info.simulated, info.x, info.y, info.z, info.speed, info.cameraYaw, info.cameraPitch,
                  info.cameraDistance);
    job.csvLine = line;
    job.image = std::move(image);
    const std::string path = (std::filesystem::path(folder_) / job.name).string();
    {
        std::lock_guard<std::mutex> lock(mutex_);
        if (!shot && queue_.size() >= kMaxQueued) {
            ++dropped_;
            return;
        }
        if (!shot) ++frames_;  // numbers stay consecutive for ffmpeg
        queue_.push_back(std::move(job));
    }
    wake_.notify_one();
    if (shot) core::logInfo("screenshot: " + path);
}

void FrameRecorder::run() {
    for (;;) {
        Job job;
        {
            std::unique_lock<std::mutex> lock(mutex_);
            wake_.wait(lock, [this] { return stop_ || !queue_.empty(); });
            if (queue_.empty()) return;  // stopping, everything written
            job = std::move(queue_.front());
            queue_.pop_front();
        }
        // The window ignores alpha; save the frame as it is seen.
        for (size_t p = 3; p < job.image.rgba.size(); p += 4) job.image.rgba[p] = 255;
        const std::string path = (std::filesystem::path(folder_) / job.name).string();
        if (!core::writePng(path, job.image.width, job.image.height, job.image.rgba, kCompression)) {
            core::logError("cannot write " + path);
            continue;
        }
        std::lock_guard<std::mutex> lock(mutex_);
        csv_ << job.csvLine << std::flush;  // in the order frames finish; the file column says which
    }
}

} // namespace viewer
