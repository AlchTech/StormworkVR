#include "frame_timer.hpp"
#include "render_gl.hpp"
#include <cstdio>

namespace {
void(APIENTRY* GenQueries)(GLsizei, GLuint*);
void(APIENTRY* QueryCounter)(GLuint, GLenum);
void(APIENTRY* GetQueryObjectui64v)(GLuint, GLenum, unsigned long long*);
}  // namespace

void FrameTimer::install() {
    ready_ = load_gl(GenQueries, "glGenQueries") && load_gl(QueryCounter, "glQueryCounter") && load_gl(GetQueryObjectui64v, "glGetQueryObjectui64v");
    if (ready_) GenQueries(12, clocks_[0]);
    report_at_ = GetTickCount64() + 2000;
}

double FrameTimer::since(LARGE_INTEGER from) {
    LARGE_INTEGER now, frequency;
    QueryPerformanceCounter(&now);
    QueryPerformanceFrequency(&frequency);
    return double(now.QuadPart - from.QuadPart) * 1000 / double(frequency.QuadPart);
}

void FrameTimer::stamp(int step) { if (ready_) QueryCounter(clocks_[index_][step], 0x8E28 /* GL_TIMESTAMP */); }

void FrameTimer::collect() {
    if (!ready_ || !used_[index_]) return;
    unsigned long long t[3];
    for (int i = 0; i < 3; ++i) GetQueryObjectui64v(clocks_[index_][i], 0x8866 /* GL_QUERY_RESULT */, &t[i]);
    gpu_ms_[0] += double(t[1] - t[0]) / 1e6;
    gpu_ms_[1] += double(t[2] - t[1]) / 1e6;
    ++gpu_frames_;
    used_[index_] = false;
}

void FrameTimer::begin() {
    index_ = (index_ + 1) % 4;
    collect();
    stamp(0);
    QueryPerformanceCounter(&began_);
}

void FrameTimer::left_done() {
    game_ms_ += since(began_);
    stamp(1);
    QueryPerformanceCounter(&replay_);
}

void FrameTimer::right_done() {
    replay_ms_ += since(replay_);
    stamp(2);
    used_[index_] = true;
    ++frames_;
}

void FrameTimer::report(const std::string& details, Log log) {
    report_at_ = GetTickCount64() + 5000;
    char line[256];
    std::snprintf(line, sizeof(line), "relief : %u images, jeu %.1f ms, relecture %.1f ms, carte graphique %.1f + %.1f ms, %s", frames_, frames_ ? game_ms_ / frames_ : 0.0,
                  frames_ ? replay_ms_ / frames_ : 0.0, gpu_frames_ ? gpu_ms_[0] / gpu_frames_ : 0.0, gpu_frames_ ? gpu_ms_[1] / gpu_frames_ : 0.0, details.c_str());
    log(line);
    frames_ = gpu_frames_ = 0;
    game_ms_ = replay_ms_ = gpu_ms_[0] = gpu_ms_[1] = 0;
}
