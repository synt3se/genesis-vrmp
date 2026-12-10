app_private_inc = include_directories('src')
app_tested_sources = files('src/render/water_layer.cpp', 'src/cartography/elevation_map.cpp',
                           'src/cartography/shoreline.cpp', 'src/cartography/terrain_color.cpp',
                           'src/cartography/terrain_painter.cpp')
if sdl3_dep.found()
    app_tested_sources += files('src/render/camera.cpp')
    app_sources = app_tested_sources + files(
        'src/main.cpp', 'src/app.cpp', 'src/render/map_view.cpp', 'src/render/load_terrain_atlas.cpp',
        'src/render/transport_layer.cpp', 'src/render/resource_layer.cpp',
        'src/render/city_labels.cpp', 'src/render/decor_layer.cpp',
        'src/ui/imgui_layer.cpp', 'src/ui/sidebar.cpp', 'src/ui/biome_legend.cpp',
        'src/ui/minimap.cpp',
    )
endif
