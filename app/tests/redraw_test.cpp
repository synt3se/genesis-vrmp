#include "doctest.h"

#include "ui/redraw.hpp"

namespace genesis {
namespace {

void settle(Redraw& redraw) {
    for (std::uint64_t time = 0; time <= 100; time += 16) {
        if (redraw.due(time)) { redraw.presented(time); }
    }
    REQUIRE_FALSE(redraw.pending());
}

TEST_CASE("В покое оба окна ждут событий, ввод в редакторе не будит карту") {
    Redraw map, editor;
    REQUIRE(map.due(0));
    REQUIRE(editor.due(0));
    settle(map);
    settle(editor);
    CHECK_FALSE(map.due(60000));
    CHECK_FALSE(editor.due(60000));

    editor.request();
    REQUIRE(editor.due(60000));
    editor.presented(60000);
    CHECK(editor.due(60016)); // ImGui ещё может обрабатывать отпускание кнопки.
    CHECK_FALSE(map.pending());
    // После изменения сплайна карта получает один кадр без локального ввода.
    map.presented(60016);
    CHECK_FALSE(map.pending());
}

TEST_CASE("Подсказки получают отложенный кадр, новое событие обрабатывается сразу") {
    Redraw redraw;
    settle(redraw);
    redraw.pointerMoved(1000);
    for (std::uint64_t time = 1000; time < 1100; time += 16) {
        if (redraw.due(time)) { redraw.presented(time); }
    }
    REQUIRE(redraw.pending());
    CHECK_FALSE(redraw.due(1100));
    redraw.request();
    CHECK(redraw.due(1100));

    std::uint64_t last = 0;
    for (std::uint64_t time = 1100; time <= 2000; time += 16) {
        if (redraw.due(time)) {
            last = time;
            redraw.presented(time);
        }
    }
    CHECK(last >= 1400);
    CHECK_FALSE(redraw.pending());
    CHECK_FALSE(redraw.due(60000));
}

} // namespace
} // namespace genesis
