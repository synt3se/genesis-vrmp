# Genesis

Генератор строит рельеф, моря и озёра по заданному seed.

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

Each cell covers 16 × 16 m. Under **Рельеф**, adjust the scale of each noise field in meters.
The continentalness spline places the coast at C = −0.18 and height 0.30.
Increase **сдвиг эрозии** to lower the peaks while keeping the shoreline fixed.

Toggle **3D** at the top of the sidebar. Both views share the same height field and
let you inspect continentalness, erosion, and peaks and valleys (P&V) as separate layers.
Click a cell to see its center in meters and all three noise values.
Changing the terrain controls updates the preview and preserves the camera.
The **масштаб Z** slider adjusts vertical exaggeration and shading for display only.
Use **Сетка** for a wireframe overlay. The **Высоты** layer reveals the ground under water,
and **Водоёмы** distinguishes seas from lakes.

| Input | Action |
| --- | --- |
| Left drag in 3D | Rotate and tilt |
| Right drag | Pan |
| Mouse wheel | Zoom around the pointer |
| Left click | Inspect a cell |
| Home | Reset the active camera |

Run `build/genesis --map assets/demo/seed42.txt` to view the bundled snapshot.
The viewer reads terrain and water from `GENESIS_VISUAL_MAP 2` files and ignores
other surface details and river segments. These files lack the three noise fields,
so their layer menu shows only terrain, heights, and water.

## Developing

- `libgenesis/` contains the world model and the terrain and water generation stages.
- `app/` contains the SDL3 and Dear ImGui interface, map rendering, snapshot loader, and input handling.

