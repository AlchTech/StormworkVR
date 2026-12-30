// Travail qui peut ne jamais finir (SteamVR qui ne repond plus) : fait a part, on ne l'attend qu'un temps.
#pragma once
#include <atomic>
#include <chrono>
#include <memory>
#include <thread>
#include <utility>

class Aside {
    std::shared_ptr<std::atomic<bool>> done_;
public:
    // Vrai si le travail a fini dans le delai. Sinon il continue seul : busy() reste vrai jusqu'a sa fin.
    template <class Work>
    bool run(Work work, int milliseconds) {
        const auto done = done_ = std::make_shared<std::atomic<bool>>(false);
        std::thread([done, work = std::move(work)]() mutable { work(); *done = true; }).detach();
        const auto end = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
        while (!*done && std::chrono::steady_clock::now() < end) std::this_thread::sleep_for(std::chrono::milliseconds(2));
        return *done;
    }
    bool busy() const { return done_ && !*done_; }
};
