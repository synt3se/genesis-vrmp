#pragma once

#include <cstdint>
#include <limits>

namespace genesis {

// Каждый контекст ImGui обрабатывает свою очередь ввода и свои таймеры.
// Время в миллисекундах SDL_GetTicks().
class Redraw {
public:
    void request() {
        frames_ = 3;
        next_ = 0;
    }

    void pointerMoved(std::uint64_t now) {
        request();
        // ImGui показывает отложенные подсказки через 150–400 мс.
        hoverUntil_ = now + 500;
    }

    [[nodiscard]] bool pending() const { return next_ != idle; }
    [[nodiscard]] bool due(std::uint64_t now) const { return now >= next_; }

    void presented(std::uint64_t now) {
        // Нажатие и отпускание в одной очереди ImGui разносит по разным кадрам.
        if (frames_ > 0) { --frames_; }
        if (frames_ > 0) {
            next_ = 0;
        } else if (now < hoverUntil_) {
            next_ = now + 80;
        } else {
            next_ = idle;
        }
    }

private:
    static constexpr auto idle = std::numeric_limits<std::uint64_t>::max();
    int frames_ = 3;
    std::uint64_t next_ = 0;
    std::uint64_t hoverUntil_ = 0;
};

} // namespace genesis
