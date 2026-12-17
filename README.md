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
By default, the continentalness spline places the coast at C = −0.18 and height 0.30.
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

### Editing terrain splines

On a generated map, click **Рельеф → Сплайны рельефа...** to open a separate window.
The three graphs meet at the selected point in the height table. Select a point on
any curve or use the arrows to see the other two curves at that coordinate. The colored
label on each horizontal axis shows its selected input. The vertical axis shows height H.
Selecting a different E displays a different height profile at the same C coordinates.

- Drag vertically to change the height. Hold Shift to keep the horizontal coordinate fixed.
- Drag horizontally to move that knot across all profiles on its axis. The endpoints stay at −1 and +1.
- Enter exact coordinates or a height in the fields above the graphs. Press Enter to apply.
- Click **Берег** to select the coastline. Moving it left reduces water coverage.
  The dashed line marks the water surface. The ocean floor and shore each use a single
  height per continentalness knot across all erosion and P&V values. To change one of
  these heights, use the C graph or the **Высота H** field.

The map updates live. Use Ctrl+Z and Ctrl+Y to undo and redo, or **Сбросить** to restore
the default curves. Edits survive seed changes and closing the editor for the current
app session. Press Escape outside a text field to close the editor.

## Developing

- `libgenesis/src/generation.cpp` validates requests and decides which values to recalculate.
  `terrain.cpp` samples the three noise fields and applies the splines. A spline edit
  reuses those samples. `water_bodies.cpp` classifies seas and lakes.
- `app/src/visual_map.hpp` gives the viewer a read-only view of either a generated world
  or a v2 snapshot. Reacquire the view after updating the generator.
- `app/src/cartography/map_image.cpp` builds the pixel colors for all layers.
  `render/map_view.cpp` handles cameras, picking, and texture updates.
- `app/src/spline_state.cpp` handles selection, dragging, and undo history.
  `ui/spline_editor.cpp` draws the controls and graphs.
- `app/src/app.cpp` coordinates both windows. Each `UiWindow` owns its SDL renderer,
  ImGui context, and redraw schedule.

Run `meson test -C build-model --print-errorlogs` to test the generator, map layers,
3D projection, and spline edits without SDL. The GUI build also tests the 2D camera.

