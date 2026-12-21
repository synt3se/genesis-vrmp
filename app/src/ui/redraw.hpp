#pragma once

#include <cstdint>
#include <optional>

namespace genesis {

// Каждый контекст ImGui обрабатывает свою очередь ввода и свои таймеры.
// Время в миллисекундах SDL_GetTicks().
class Redraw {
public:
    void request() {
        frames_ = inputFrames;
        next_ = 0;
    }

    void pointerMoved(std::uint64_t now) {
        request();
        // ImGui показывает отложенные подсказки через 150–400 мс.
        hoverUntil_ = now + 500;
    }

    [[nodiscard]] bool pending() const { return next_.has_value(); }
    [[nodiscard]] bool due(std::uint64_t now) const { return next_ && now >= *next_; }

    void presented(std::uint64_t now) {
        if (frames_ > 0) { --frames_; }
        if (frames_ > 0) {
            next_ = 0;
        } else if (now < hoverUntil_) {
            next_ = now + 80;
        } else {
            next_.reset();
        }
    }

private:
    // Нажатие и отпускание в одной очереди ImGui разносит по разным кадрам.
    static constexpr int inputFrames = 3;
    int frames_ = inputFrames;
    std::optional<std::uint64_t> next_ = 0;
    std::uint64_t hoverUntil_ = 0;
};

} // namespace genesis
