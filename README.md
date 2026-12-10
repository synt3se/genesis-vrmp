# Genesis

Процедурная генерация местности с поддержкой высотности, водоёмов и деревень. Генерация происходит на основе seed и указанных размера карты, доли воды, числа городов, требований к торговым путям.

## Building

`libgenesis/` contains the world model, terrain generator, and map snapshot loader. `app/` contains the SDL3 and Dear ImGui interface, map rendering, and input handling.

```
meson setup build
meson compile -C build
```

To build the model library on its own:

```
meson setup build-model -Dgui=disabled
meson compile -C build-model libgenesis
```

The GUI requires SDL3 3.4 or newer.

