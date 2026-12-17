# Genesis

Генератор строит рельеф, водоёмы, климат, реки и биомы по заданному seed.

## Building

Dependencies:

- Run-time
  - SDL3 3.4 or newer
- Build-time
  - Clang or GCC
  - Git
  - Meson
  - Ninja

```sh
git submodule update --init -- third_party/imgui
meson setup build
meson compile -C build
```

To build the model library on its own:

```sh
meson setup build-model -Dgui=disabled
meson compile -C build-model libgenesis
```

To test:

```sh
meson test -C build
```

## Running

Run `build/genesis --seed 42` to generate terrain. Press Space to increment the seed.

Run `build/genesis --map assets/demo/seed42.txt` to view the bundled snapshot.
The viewer reads `GENESIS_VISUAL_MAP 2` files. Each cell stores elevation, biome and
water depth. River segments follow the cells. Version 1 snapshots are incompatible.

## Developing

- `libgenesis/` contains the world model and the generation graph.
- `app/` contains the SDL3 and Dear ImGui interface, map rendering, snapshot loader, and input handling.

