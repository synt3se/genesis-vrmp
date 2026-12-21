# Genesis

Генератор строит рельеф, водоёмы, реки, климат, биомы, участки ресурсов, поселения и дороги по заданному seed.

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

Meson copies the v2 biome atlas and six decoration sheets into
`build/assets/terrain/` and seven map icons into `build/assets/map-symbols/`.
The resource overlay uses timber, grain, stone, and ore. Settlements and
crossings use the city and bridge icons. The build also includes the fish icon.
Keep the `assets` directory next to the executable if you move it. Missing PNGs
are logged and the viewer uses the remaining artwork.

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

The terrain layer uses the same ground textures in 2D and 3D. On generated 2D
maps, zoom in to see trees, shrubs, grasses, reeds and boulders. Their positions
depend on the seed and world coordinates. The minimap and distant overview
use one color per cell. Climate filters tint the artwork along with the ground.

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
The viewer reads terrain, water and saved river segments from
`GENESIS_VISUAL_MAP 2` files. These files lack the noise fields,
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

Under **Генерация**, two controls affect temperature in 2D and 3D.

- **Базовая температура** sets the base for world generation, from −20 to
  +40 °C (default +14 °C). The generator uses the local temperature and
  humidity to place deserts, wetlands and forests. Changing the base can
  move resource areas and affect which rivers cross deserts.
- **Сезонная поправка** shifts each cell's temperature by −50 to +50 °C
  (default 0 °C). Use it to change snow, ice and the forest–taiga transition
  while preserving desert and wetland boundaries and river courses. Grain
  disappears wherever snow settles. Ctrl-click a slider to enter an exact value.

Under **Рельеф**, **температура** (2048 m) and **влажность** (1280 m) set the size
of warm or cold regions and wet or dry regions independently. Larger scales spread
features farther apart.

Local temperature noise can shift the base temperature by up to 26 °C.
Below a base of −10 °C, each degree of cooling reduces that range by 1 °C.
At a base of −20 °C, the warmest possible cell is −4 °C. Each 0.1 of
elevation above the water surface subtracts another 3.2 °C. The generator
limits this local generation temperature to −20 through +40 °C. It then
adds the seasonal offset and applies the same limits to the current
temperature. Humidity comes from its own noise.

`world.generationClimateAt(cell)` returns the generation climate.
`world.climateAt(cell)` and the temperature overlay use the current climate.
The inspector shows both temperatures when the seasonal offset is nonzero.
The first matching rule determines the biome.

| Biome | Rule |
| --- | --- |
| Sea or lake | Use the water classification for the current view |
| Mountain | Dry land at normalized elevation 0.60 or higher |
| Swamp | At most 0.012 above water, generation temperature above 5 °C and at least 76% humidity |
| Beach | At most 0.010 above water with water in one of the eight adjacent cells |
| Desert | Generation temperature of at least 18 °C and below 32% humidity |
| Taiga | At least 55% humidity and current temperature at or below 5 °C |
| Forest | At least 55% humidity and current temperature above 5 °C |
| Meadow | Remaining dry land |

### Snow and ice

Snow and ice use the current temperature. Snow can cover any land cell.
At +2 °C it takes at least 77% humidity.
Each degree of cooling lowers the threshold by eight percentage points.
At 0 °C the threshold is 61%, at −2 °C it is 45%, and at −8 °C even the
driest ground has snow. Above +2 °C the ground is bare.

Lakes and seas freeze at 0 °C and rivers at −3 °C. Each cell uses its local
temperature, so a lake can have both open water and ice. The terrain and
water layers show ice in pale blue. Flow arrows show the current under river
ice. The inspector shows **Снег** and **Лёд** alongside the underlying biome.
On seed 42, the starting lake is partly frozen at a base of −10 °C. Lower
the base to −20 °C to freeze the whole lake. Its warmest cell at (38, 76)
reads −5.6 °C in both views. Inspect (64, 85) to see both flags on a
frozen river through a snowy meadow. The grain returns when the snow melts.

To compare the controls on seed 42, select (30, 45). At the default base
of +14 °C the cell is a desert at +22.0 °C. Set the base to +6 °C and it
becomes meadow at +14.0 °C. Restore the base to +14 °C and set the seasonal
offset to −34 °C. The desert is now snow-covered at −12.0 °C, and the
forest at (15, 94) becomes taiga.

`world.terrain.phenomena[cell]` stores land snow and lake or sea ice in a
16-bit field. `world.phenomenaAt(cell)` includes river ice once the drainage
network is known. Use `world.hasSnow(cell)` and `world.hasIce(cell)` to check
the flags. Snow and ice leave water depth and drainage intact.

### Rivers

Rivers appear on **Биомы и рельеф** and **Водоёмы** in 2D and 3D.
On **Водоёмы**, enable **Направление течения** and zoom in to see flow
arrows. Hover over a channel to see its discharge, elevation, and drop
to the next cell. At a river mouth the drop is measured to the water surface.
For example, on seed 42 the river crosses a grain patch at (64, 85)
and flows west through (63, 85) into the lake at (62, 85).
Rivers stay visible across highlighted resources and leave the areas intact.

Some rivers end inland. On seed 7, follow the arrows north to (51, 33).
The channel tapers to a point and the inspector says **Река уходит в грунт**.
The model assumes water soaks into the ground in a dry depression where
humidity is at most 40% and all eight neighbors are higher.
`world.hydro.isInlandSink(cell)` identifies these depressions. Check
`world.hydro.isRiver(cell)` as well to find one that receives a visible river.

On finite maps, Priority-Flood starts at lakes, seas, inland sinks and
dry map edges. It uses a copy of the terrain to route runoff through other
depressions. Each upstream cell drains to its steepest downhill neighbor
(D8). Humidity supplies local runoff and tributaries add their flow downstream.
A visible river must descend at every step on the original terrain.

A source needs at least 40% humidity and a path of at least eight land cells,
including the source. The required flow drops from 120 on plains to 5.5 on
steep mountain slopes or 6 on other steep slopes. Routes crossing desert
require at least 220 units of flow at the source.

The scrolling map searches up to 60 steps from lakes, seas and inland sinks
and collects runoff along paths up to 64 steps long. The 128-cell margin
keeps rivers stable as you pan. The finite 3D preview also drains to map
edges, so routes and discharge can differ. Across seeds 0–127, the default
128 × 128 starting area averages 7.1 sources in 2D and 5.5 in 3D, including
tributaries. Individual maps vary.

### Resources

**Ресурсы** is on by default for generated terrain in 2D and 3D. The overlay
tints and outlines each resource area. Hover or select a cell to inspect its
resource even when the overlay is hidden. Climate and diagnostic layers, the
minimap and imported snapshots omit the overlay.

| Resource | Tint | Where it occurs |
| --- | --- | --- |
| Timber | Green | Every forest and taiga cell, including gaps between tree sprites |
| Grain | Gold | Snow-free parts of meadow patches |
| Stone | Blue-gray | Mountain cells outside iron deposits |
| Iron ore | Orange | Smaller deposits in mountains, including under snow |

`world.resourceAt(cell)` returns one `Resource` value, including `Resource::None`.
Snow-covered meadow cells return `Resource::None`. When the snow melts, grain
returns in the same locations. River ice alone has no effect on grain. Timber,
stone and iron remain available under snow.

Grain and iron use separate seeded OpenSimplex2 fields sampled in world
coordinates. Both use two octaves, gain 0.18 and a threshold above 0.48.
The noise scales are 448 m for grain and 240 m for iron. Over the default
128 × 128 starting areas for seeds 0 through 255, grain covers 18.77% of all
meadow cells (19.99% of snow-free ones) and iron covers 20.03% of mountain cells.

Cells of the same resource join across shared edges. The viewer places an
icon near the center of each area, inside its outline. Zoom in to reveal
icons on patches too small for a 12-pixel symbol. For areas extending beyond
the loaded 2D window or partially hidden in 3D, the icon position follows the
available part of the area. Panning leaves the resource in each cell unchanged.

### Settlements and roads

**Поселения** shows village boundaries, roads and bridges on generated terrain
in 2D and 3D. It starts on and works independently of **Ресурсы**. Select a
village cell to see the area in hectares and walking distances to fields and
woodland. Select a road or bridge to see where it leads.

Under **Генерация**, **Плотность населения** sets the target density from
**0 to 4 villages per 128 × 128 district** (about 4.2 km²). Release the slider
to apply the value. At 0 all villages and roads disappear. The default of 0.75
keeps the previous placement. At 1.5, districts get one or two villages where
space and resources allow. Increasing density keeps existing villages in place
and connects new ones to the road network.

Each village is 7 cells (112 m) across. Within a district, centers are at
least 24 cells (384 m) apart.
The entire site must fit on gently sloping meadow clear of fields and rivers.
From its edge, a grain field must be within 10 steps (160 m) and forest or
taiga within 20 steps (320 m). Each step crosses a shared cell edge on land.
Nearby fresh water improves a site's score. Snow can hide the grain, but the
underlying field, village and roads stay in place as the season changes.

Roads connect reachable villages, favoring gentle slopes and shared routes.
They can bridge one river cell between opposite banks. Lakes and seas remain
impassable year-round. Each network can extend one branch each to stone and
iron more than 160 m from village centers. Isolated islands have separate networks.

The scrolling map plans local roads in fixed 128 × 128 districts and links
neighboring districts across their shared edges. Two diagonally opposite
villages can connect across the intervening districts when both are empty.
The finite 3D map plans
routes over the whole map. The two views can have different village sites
and roads because their rivers and shorelines can differ.

On seed 42, select (59, 9) to inspect a 0.87 ha village with fields and
woodland both 16 m away. In 2D follow the road south over the bridge at
(78, 83) to the next village at (100, 223). In 3D the default map ends
before that village. Increase the map size to see more districts.
Across the default finite maps for seeds 0 through 127, 96 had one village
and 32 had none.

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

The `GENESIS_SETTINGS 9` text format stores the seed, grid dimensions, population density, five noise
scales, base temperature, seasonal offset, erosion bias and every spline knot
and height. It also stores the layer, 3D, wireframe, resource visibility, river
flow arrows, settlement visibility, 2D mode, climate overlay opacity, vertical scale and lighting controls.
In `heights`, each group of five rows belongs
to one continentalness knot. Rows run in erosion order and columns in P&V order.
The coast knot determines the water surface. Camera position, selection and undo
history stay local to the session.

Import validates the entire file before updating the map and any open spline editor.
If validation fails, the dialog reports the affected field and the current map stays
unchanged. Settings are available only for generated maps. Use `--map` for v2 snapshots.
Versions 1 through 8 load with `populationDensity` set to 0.75.
Versions 1 through 7 load with settlements and roads visible.
Versions 1 through 6 load with a seasonal offset of 0 °C.
Versions 1 through 5 use the original base temperature of +14 °C.
Versions 1 through 4 load with flow arrows off. Versions 1 through 3 load
with resources visible. Versions 1 and 2 load
with 55% climate opacity. Version 1 presets also use
the default climate scales and normal 2D mode. Use
**Сбросить настройки** in the main window to try the new defaults with the same seed.

### Incremental generation

Keep a `WorldGenerator` and call `update(request)` after editing settings.
The first request builds a world. Repeating it does no work. Use
`changes()` to see the stages that ran. A rejected request leaves the last
valid map intact. An explicit `generate(request)` starts over.

| Edit | What the generator recalculates |
| --- | --- |
| Population density | Selects villages from cached sites. Roads update only when the selection changes. |
| Seasonal offset | Snow, ice and the forest/taiga distinction. Grain availability follows snow cover. |
| Base temperature | Climate and surface conditions using the saved noise, heights and water. |
| Temperature noise scale | The temperature noise field and the same steps as a base temperature edit. |
| Humidity noise scale | The humidity field, climate, surface, drainage, rivers, settlements and roads. |
| Relief noise scale or erosion bias | The affected noise field, then elevations and their dependent layers. |
| Spline | Elevations and dependent layers using the five saved noise fields. |
| Seed, finite map size or origin | The entire finite map. |

Temperature changes preserve drainage directions and accumulated flow.
If a desert boundary moves, the generator checks river channels again.
Changes that affect access to resources or travel costs also update villages
and roads. Switching between forest and taiga leaves those routes intact.

### Scrolling and caching

The 2D view generates 64 × 64 cell tiles on demand and keeps up to 2209 recently
used tiles in memory (about 293 MiB of noise, elevation, generation climate
and phenomena data at capacity, excluding the assembled window and images).
The main map includes a margin of 404 cells on each side for water, access to
woodland and roads crossing district boundaries. The oldest unused
tiles are evicted first. Changing the seed clears the cache. Other generation
edits retain the tiles. Each tile remembers the settings used to calculate it
and catches up on the next access. Climate edits update the assembled window
in place. The minimap uses that window when it covers the starting area and
its water margin. Otherwise it keeps a separate landscape in memory.
Layer and lighting changes only repaint the map. Nothing is written to disk.

The generator supports cell coordinates from −2³⁰ through 2³⁰ − 1 on each axis.
The view reserves space for surrounding cells at the numeric limits. At maximum
zoom-out the longer visible side spans up to 2048 cells so the active area fits
in the cache. You can keep panning at every zoom level.

## Developing

- `libgenesis/src/generation.cpp` validates requests and decides which values to recalculate.
  `terrain.cpp` samples five noise fields and applies the height splines to the first
  three. A spline edit reuses all samples. `water_bodies.cpp` classifies seas and
  lakes. Generated worlds keep the climate, current biome, potential resource
  and surface conditions for each cell in memory. River ice also depends on the
  channel mask of the current view. After hydrology, `settlements.cpp` uses
  `world.potentialResourceAt(cell)` to locate fields even under snow.
  `roads.cpp` connects villages and deposits. Cell indices in `world.settlements`
  and `world.roads` refer to the current world.
- `GenerationRequest::origin` gives the signed world coordinates of the first
  cell. Array indices stay local. `app/src/terrain_cache.cpp` combines tiles
  before classifying water and keeps neighboring cells available for shading.
  `libgenesis/src/cell_workers.cpp` splits independent ranges of cells among
  the caller and up to three persistent worker threads. This includes noise,
  elevation, climate, biomes, resources, drainage checks and map colors.
  Flow accumulation retains a fixed order at confluences. Workers sleep
  between jobs. SDL rendering stays on the main thread.
- `app/src/visual_map.hpp` gives the viewer a read-only view of either a generated world
  or a v2 snapshot. Reacquire the view after updating the generator.
- `app/src/cartography/map_image.cpp` builds the cell colors for all layers.
  `cartography/terrain_assets.cpp` adds texture detail from the atlas and places
  decorations. `render/map_view.cpp` handles cameras, picking, and texture updates.
- `app/src/spline_state.cpp` handles selection, dragging, and undo history.
  `ui/spline_editor.cpp` draws the controls and graphs.
- `app/src/settings.cpp` defines the text format for both reading and writing.
  `settings_file.cpp` handles file access and `ui/settings_dialog.cpp` presents the dialog.
- `app/src/app.cpp` coordinates both windows. Each `UiWindow` owns its SDL renderer,
  ImGui context, and redraw schedule.

Run `meson test -C build-model --print-errorlogs` to test the generator, map layers,
3D projection, and spline edits without SDL. The GUI build also tests the 2D camera.

