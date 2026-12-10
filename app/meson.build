app_private_inc = include_directories('src')
app_tested_sources = files('src/render/water_layer.cpp', 'src/cartography/elevation_map.cpp',
                           'src/cartography/shoreline.cpp', 'src/cartography/terrain_color.cpp',
                           'src/cartography/terrain_painter.cpp')
app_test_sources = files('tests/main.cpp', 'tests/cartography/biome_transition_test.cpp',
                         'tests/cartography/elevation_map_test.cpp', 'tests/render/water_layer_test.cpp')
app_test_deps = [genesis_dep]

if sdl3_dep.found()
    app_tested_sources += files('src/render/camera.cpp')
    app_test_sources += files('tests/render/camera_test.cpp')
    app_test_deps += sdl3_dep.partial_dependency(compile_args : true, includes : true)

    app_sources = app_tested_sources + files(
        'src/main.cpp', 'src/app.cpp', 'src/render/map_view.cpp', 'src/render/load_terrain_atlas.cpp',
        'src/render/transport_layer.cpp', 'src/render/resource_layer.cpp',
        'src/render/city_labels.cpp', 'src/render/decor_layer.cpp',
        'src/ui/imgui_layer.cpp', 'src/ui/sidebar.cpp', 'src/ui/biome_legend.cpp',
        'src/ui/minimap.cpp',
    )
endif
