#include "scrolling_window.hpp"

#include <algorithm>
#include <chrono>
#include <utility>

namespace genesis {
namespace {

// При движении камеры меняем окно с шагом в район, оставляя время
// на сборку соседнего окна до выхода за пределы уже готовых клеток.
constexpr int step = kDistrictSide;
constexpr int border = ScrollingWindow::padding;

int extent(int length) {
    // Нечётное число районов с центром в середине текущего района.
    const int districts = (length + step - 1) / step;
    return ((districts + 2) | 1) * step + 2 * border;
}

int alignOrigin(int start, int length, int span) {
    const int center = start + length / 2;
    const int snapped = center - ((center % step + step) % step) + step / 2;
    constexpr int extra = (step - border % step) % step;
    return std::clamp(snapped - span / 2, limits::cellCoordinate.min + extra,
                      limits::cellCoordinate.max - span + 1 - extra);
}

bool covers(const World& world, GridOrigin origin, GridSize size, int margin) {
    return origin.x >= world.origin.x + margin && origin.y >= world.origin.y + margin &&
           origin.x + size.width <= world.origin.x + world.size.width - margin &&
           origin.y + size.height <= world.origin.y + world.size.height - margin;
}

} // namespace

bool ScrollingWindow::ready() const {
    return pending() && next_.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

void ScrollingWindow::configure(const GenerationRequest& request) {
    if (settings_ && settings_->seed == request.seed && settings_->spec.terrain == request.spec.terrain &&
        settings_->spec.populationDensity == request.spec.populationDensity) { return; }
    if (pending()) { (void)next_.get(); }
    recent_.clear();
    if (tiles_.configure(request.seed, request.spec.terrain, &current_, padding,
                         request.spec.populationDensity)) {
        current_ = {};
    }
    settings_ = request;
}

const World* ScrollingWindow::minimap(GridSize size) {
    if (covers(current_, {}, size, kSeaSpan)) { return &current_; }
    return pending() ? nullptr : tiles_.minimap(size);
}

bool ScrollingWindow::prepare(GridOrigin origin, GridSize size, bool scrolling) {
    if (!scrolling && covers(current_, origin, size, padding)) { return true; }
    const int required = scrolling ? kSeaSpan : padding;
    const auto previous = std::exchange(lastView_, origin);
    const GridSize span{extent(size.width), extent(size.height)};
    const GridOrigin target{alignOrigin(origin.x, size.width, span.width),
                            alignOrigin(origin.y, size.height, span.height)};
    const auto matches = [&](const World& world) {
        return world.origin == target && world.size.width == span.width && world.size.height == span.height;
    };
    const auto install = [&](World&& next) {
        recent_.store(std::move(current_), padding);
        current_ = std::move(next);
    };

    // При быстрой прокрутке не ставим в очередь все промежуточные положения.
    // Если камера ушла дальше, можно использовать и перекрывающееся окно.
    if (ready() || (pending() && !covers(current_, origin, size, required))) {
        World next = next_.get();
        if (matches(next) || (!covers(current_, origin, size, padding) && covers(next, origin, size, required))) {
            install(std::move(next));
            if (!scrolling) { return true; }
        } else {
            recent_.store(std::move(next), padding);
        }
    }
    if (matches(current_)) { return true; }
    if (auto hit = recent_.take(target, span, padding)) {
        install(std::move(*hit));
        return true;
    }
    // Первый кадр и прыжок за пределы загруженной карты требуют нового участка.
    if (!covers(current_, origin, size, required)) {
        World next;
        if (!tiles_.assemble(target, span, next, padding)) { return false; }
        install(std::move(next));
    } else if (!pending()) {
        // При непрерывном движении за время сборки камера успевает пройти
        // ещё один район. Перенос камеры и изменение зума не экстраполируем.
        const auto predict = [](int pos, int last, int length, int extent) {
            const int delta = pos - last;
            const int ahead = std::abs(delta) <= step / 4 ? std::clamp(delta * 20, -step, step) : 0;
            return alignOrigin(pos + ahead, length, extent);
        };
        auto ahead = target;
        if (span.width == current_.size.width && span.height == current_.size.height) {
            ahead = {predict(origin.x, previous.x, size.width, span.width),
                     predict(origin.y, previous.y, size.height, span.height)};
            if (ahead == current_.origin) { ahead = target; }
        }
        next_ = std::async(std::launch::async, [this, ahead, span] {
            World next;
            if (!tiles_.assemble(ahead, span, next, padding)) { return World{}; }
            return next;
        });
    }
    return true;
}

} // namespace genesis
