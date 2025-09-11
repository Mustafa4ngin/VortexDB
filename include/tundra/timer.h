#pragma once
#include <chrono>
#include <string>
#include <iostream>

namespace tundra {

class Timer {
public:
    Timer() : running_(false), elapsed_ns_(0) {}

    void start() {
        start_ = std::chrono::high_resolution_clock::now();
        running_ = true;
    }

    void stop() {
        if (running_) {
            auto end = std::chrono::high_resolution_clock::now();
            elapsed_ns_ += std::chrono::duration_cast<std::chrono::nanoseconds>(end - start_).count();
            running_ = false;
        }
    }

    void reset() {
        elapsed_ns_ = 0;
        running_ = false;
    }

    double elapsed_ms() const {
        int64_t ns = elapsed_ns_;
        if (running_) {
            auto now = std::chrono::high_resolution_clock::now();
            ns += std::chrono::duration_cast<std::chrono::nanoseconds>(now - start_).count();
        }
        return static_cast<double>(ns) / 1e6;
    }

    double elapsed_us() const { return elapsed_ms() * 1000.0; }
    double elapsed_s() const { return elapsed_ms() / 1000.0; }

private:
    std::chrono::high_resolution_clock::time_point start_;
    bool running_;
    int64_t elapsed_ns_;
};

class ScopedTimer {
public:
    explicit ScopedTimer(const std::string& label) : label_(label) {
        timer_.start();
    }
    ~ScopedTimer() {
        timer_.stop();
        std::cout << label_ << ": " << timer_.elapsed_ms() << " ms" << std::endl;
    }
private:
    std::string label_;
    Timer timer_;
};

} // namespace tundra
