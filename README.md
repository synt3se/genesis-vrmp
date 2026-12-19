# Genesis

Генератор строит рельеф, водоёмы, климат и биомы по заданному seed.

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

In 2D, hold the right mouse button and drag to explore the generated world in any
direction. The inspector shows signed cell coordinates and meters, including west
and north of the origin. Press Home to return to the starting area. Width and
height set the starting area and the finite 3D preview. Switching back to 2D
restores the camera. Imported map snapshots retain their original bounds.

The default 128 × 128 starting area spans 2048 × 2048 m. Each cell covers 16 × 16 m.
Water covers 18.2% on average across seeds 0 through 1023. Each seed has its own
shoreline. The default coast is at C = −0.415 and height 0.30.

The coastal plain rises gently to C = 0.18. Farther inland, strong erosion
(E ≥ 0.42) keeps the ground nearly level even at high P&V. Where erosion is
weak, low valleys separate rolling foothills and taller ridges.

To check for usable flat land, measure local relief (the highest minus the lowest
height in a patch). Across the same 1024 seeds, 41.3% of dry cells center a
fully dry 9 × 9 patch (144 × 144 m) with a height range of 0.010 or less.
For 17 × 17 patches (272 × 272 m), the share is 16.8%. Heights are normalized.

Under **Рельеф**, increase a noise scale to make its features wider.
**материки** (1920 m) controls the size of continents and basins. Lower it for
more small lakes. **эрозия** (1792 m) controls how far regions of similar soil
strength extend. **пики и долины** (896 m) controls the spacing of hilltops and
valleys. Increase **сдвиг эрозии** to expand inland plains while keeping the shoreline fixed.

Toggle **3D** at the top of the sidebar. Both views share the same height field and
let you inspect continentalness, erosion, and peaks and valleys (P&V) as separate layers.
Hover or click a cell to see its center in meters, terrain noise values, biome,
air temperature and humidity.
Changing the terrain controls updates the preview and preserves the camera.
The **масштаб Z** slider adjusts vertical exaggeration and shading for display only.
Use **Сетка** for a wireframe overlay. The **Высоты** layer reveals the ground under water,
and **Водоёмы** distinguishes seas from lakes. On the scrolling map, a connected
body of water at least 128 cells across on either axis counts as a sea. Smaller
bodies are lakes. Panning leaves these labels unchanged. In a finite generated
preview, water connected to the edge of the preview counts as sea.

| Input | Action |
| --- | --- |
| Left drag in 3D | Rotate and tilt |
| Right drag | Pan |
| Mouse wheel | Zoom around the pointer |
| Left click | Inspect a cell |
| Home | Reset the active camera |

Run `build/genesis --map assets/demo/seed42.txt` to view the bundled snapshot.
The viewer reads terrain and water from `GENESIS_VISUAL_MAP 2` files and ignores
other surface details and river segments. These files lack the noise fields,
so their layer menu shows only terrain, heights, and water.

### Climate and biomes

On generated 2D maps, use the radio buttons at the top of the sidebar.

| Mode | What it shows |
| --- | --- |
| **Обычная карта** | Shaded biomes and water depth. Expand **Биомы** for the color key. The dropdown also provides the terrain and noise layers. |
| **Температура** | Air temperature from −20 to +40 °C, blue to red |
| **Влажность** | Humidity from 0 to 100%, brown to blue |

Temperature and humidity tint the regular shaded map, including the water.
Use **Наложение** to adjust the tint from 0% (regular map) to 100% (climate
colors only). The two filters share one setting, initially 55%. The color scale
shows the unblended values. Hover over a cell for its numeric reading.
Switching modes keeps the camera and reuses the noise samples. Switching to 3D
shows the selected terrain layer and returning to 2D restores the last filter.

Under **Рельеф**, **температура** (2048 m) and **влажность** (1280 m) set the size
of warm or cold regions and wet or dry regions independently. Larger scales spread
features farther apart. Neither slider changes the heights or the shoreline.

The generator calculates air temperature from the temperature noise and subtracts
3.2 °C per 0.1 elevation above the water surface. Humidity comes from its own noise.
Both are procedural values. The first matching rule determines the biome.

| Biome | Rule |
| --- | --- |
| Sea or lake | Use the water classification for the current view |
| Mountain | Dry land at normalized elevation 0.60 or higher |
| Swamp | At most 0.012 above water, warmer than 5 °C and at least 76% humidity |
| Beach | At most 0.010 above water with water in one of the eight adjacent cells |
| Taiga | 5 °C or colder |
| Desert | At least 18 °C and below 32% humidity |
| Forest | At least 55% humidity |
| Meadow | Remaining dry land |

Mountains appear as exposed rock in both views. A peak at elevation 0.70 or
higher can carry a snow cap when the air is at or below −2 °C. The minimum
humidity for snow starts at 45% at −2 °C and falls by eight percentage points
per degree of cooling, down to 10%. The inspector lists **Горы** and shows **Снежная шапка** separately
when snow is present. These rules leave the terrain heights unchanged.

Each generated cell has a separate 16-bit `CellPhenomena` field in
`world.terrain.phenomena[cell]`. A snowy peak keeps its `Biome::Mountain`
biome and carries the `CellPhenomenon::Snow` flag. Read it with
`world.phenomenaAt(cell).has(CellPhenomenon::Snow)` or `world.hasSnow(cell)`.
Multiple flags can coexist. Only snow is generated so far.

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
  The dashed line marks the water surface. The sea floor and shore each use a single
  height per continentalness knot across all erosion and P&V values. To change one of
  these heights, use the C graph or the **Высота H** field.
- To widen the coastal plain, move the first land knot (C = 0.18) to the right.
- To shape the hills, select C = 0.40 and E = −0.30 and edit the P&V curve.
  At E = 0.42 the same curve is nearly level. Moving the E = 0.42 knot to the
  left expands the inland plains.
- Move the mountain knot (C = 0.72) to the right to make the climb more gradual.

The map updates live. Use Ctrl+Z and Ctrl+Y to undo and redo, or **Сбросить** to restore
the default curves. Edits survive seed changes and closing the editor for the current
app session. Press Escape outside a text field to close the editor.

### Saving and loading settings

On a generated map, use **Настройки (.txt) → Экспорт...** to save a preset and
**Импорт...** to load it. Enter a filename or a full path. The default is
`terrain-settings.txt` in the working directory shown in the dialog. The app adds
`.txt` if you omit the extension and asks before replacing an existing file.
Press Enter to confirm or Escape to cancel. To try the import, open
[`assets/demo/terrain-settings.txt`](assets/demo/terrain-settings.txt) for the default
terrain with seed 42.

The `GENESIS_SETTINGS 3` text format stores the seed, grid dimensions, five noise
scales, erosion bias, every spline knot and height, and the layer, 3D, wireframe,
2D mode, climate overlay opacity, vertical scale and lighting controls.
In `heights`, each group of five rows belongs
to one continentalness knot. Rows run in erosion order and columns in P&V order.
The coast knot determines the water surface. Camera position, selection and undo
history stay local to the session.

Import validates the entire file before updating the map and any open spline editor.
If validation fails, the dialog reports the affected field and the current map stays
unchanged. Settings are available only for generated maps. Use `--map` for v2 snapshots.
Versions 1 and 2 load with 55% climate opacity. Version 1 presets also use
the default climate scales and normal 2D mode. Use
**Сбросить настройки** in the main window to try the new defaults with the same seed.

### Scrolling and caching

The 2D view generates 64 × 64 cell tiles on demand and keeps up to 1536 recently
used tiles in memory (156 MiB of noise, elevation and phenomena data). The oldest unused
tiles are evicted first. Changing the seed or noise settings clears the tiles.
Editing splines reuses the noise and refreshes elevations and phenomena as tiles are needed.
Layer and lighting changes only repaint the map. Nothing is written to disk.

The generator supports cell coordinates from −2³⁰ through 2³⁰ − 1 on each axis.
The view reserves space for surrounding cells at the numeric limits. At maximum
zoom-out the longer visible side spans up to 2048 cells so the active area fits
in the cache. You can keep panning at every zoom level.

## Developing

- `libgenesis/src/generation.cpp` validates requests and decides which values to recalculate.
  `terrain.cpp` samples five noise fields and applies the height splines to the first
  three. A spline edit reuses all samples. `water_bodies.cpp` classifies seas and
  lakes. `climate.cpp` computes climate and biome on demand. Its `terrainPhenomena`
  function runs alongside height generation so both views and the inspector
  can read the stored flags directly.
- `GenerationRequest::origin` gives the signed world coordinates of the first
  cell. Array indices stay local. `app/src/terrain_cache.cpp` combines tiles
  before classifying water and keeps neighboring cells available for shading.
  `libgenesis/src/cell_workers.cpp` splits noise, height and pixel calculations
  among the caller and up to three persistent worker threads. Workers sleep
  between jobs. SDL rendering stays on the main thread.
- `app/src/visual_map.hpp` gives the viewer a read-only view of either a generated world
  or a v2 snapshot. Reacquire the view after updating the generator.
- `app/src/cartography/map_image.cpp` builds the pixel colors for all layers.
  `render/map_view.cpp` handles cameras, picking, and texture updates.
- `app/src/spline_state.cpp` handles selection, dragging, and undo history.
  `ui/spline_editor.cpp` draws the controls and graphs.
- `app/src/settings.cpp` defines the text format for both reading and writing.
  `settings_file.cpp` handles file access and `ui/settings_dialog.cpp` presents the dialog.
- `app/src/app.cpp` coordinates both windows. Each `UiWindow` owns its SDL renderer,
  ImGui context, and redraw schedule.

Run `meson test -C build-model --print-errorlogs` to test the generator, map layers,
3D projection, and spline edits without SDL. The GUI build also tests the 2D camera.

