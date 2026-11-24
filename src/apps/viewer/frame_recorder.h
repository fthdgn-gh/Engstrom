#pragma once

// Saves what the viewer shows, for looking at rendering problems later:
// frames at a steady rate while recording (a numbered PNG sequence that
// ffmpeg turns into a video), and single shots on request. Each image gets
// a line in <folder>/frames.csv saying when and where it was taken.
// PNGs are written by background threads (fast compression) so recording
// does not stall the frame loop; if they fall behind, frames are dropped
// (and counted).

#include "gfx/device.h"

#include <condition_variable>
#include <cstdint>
#include <deque>
#include <fstream>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace viewer {

class FrameRecorder {
public:
    // What frames.csv records with each image.
    struct Info {
        float time = 0;             // seconds since the viewer started
        float simulated = 0;        // seconds the race has simulated (what a replay's --from/--to count), 0 without one
        float x = 0, y = 0, z = 0;  // the car (or the camera's target), track space, cm
        float speed = 0;            // km/h, 0 without a car
        float cameraYaw = 0, cameraPitch = 0, cameraDistance = 0;  // degrees (as --yaw, --pitch), cm
    };

    // `framesPerSecond` 0: only single shots.
    FrameRecorder(std::string folder, float framesPerSecond);
    ~FrameRecorder();
    FrameRecorder(const FrameRecorder&) = delete;
    FrameRecorder& operator=(const FrameRecorder&) = delete;

    // Whether a recorded frame is due `seconds` after the last call.
    bool due(float seconds);

    // Queues `image` as the next recorded frame (frame_00001.png, ...) or as
    // a single shot (shot_001.png, ...).
    void save(gfx::Image image, const Info& info, bool shot);

    const std::string& folder() const { return folder_; }

private:
    struct Job {
        gfx::Image image;
        std::string name;
        std::string csvLine;
    };
    void run();

    std::string folder_;
    float interval_ = 0, untilNext_ = 0;
    int frames_ = 0, shots_ = 0, dropped_ = 0;
    std::ofstream csv_;  // written under mutex_

    std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<Job> queue_;
    bool stop_ = false;
    std::vector<std::thread> writers_;
};

} // namespace viewer
