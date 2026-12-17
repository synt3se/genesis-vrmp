app_private_inc = include_directories('src')
app_tested_sources = files('src/visual_map.cpp', 'src/snapshot.cpp', 'src/ui/spline_cursor.cpp',
                           'src/render/terrain_3d.cpp', 'src/render/water_layer.cpp',
                           'src/cartography/elevation_map.cpp',
                           'src/cartography/terrain_color.cpp')
app_test_sources = files('tests/main.cpp', 'tests/visual_map_test.cpp', 'tests/spline_cursor_test.cpp',
                         'tests/redraw_test.cpp',
                         'tests/render/terrain_3d_test.cpp',
                         'tests/cartography/elevation_map_test.cpp', 'tests/render/water_layer_test.cpp')
app_test_deps = [genesis_dep]

if sdl3_dep.found()
    app_tested_sources += files('src/render/camera.cpp')
    app_test_sources += files('tests/render/camera_test.cpp')
    app_test_deps += sdl3_dep.partial_dependency(compile_args : true, includes : true)

    app_sources = app_tested_sources + files(
        'src/main.cpp', 'src/app.cpp', 'src/render/map_view.cpp',
        'src/ui/imgui_layer.cpp', 'src/ui/sidebar.cpp',
        'src/ui/spline_editor.cpp', 'src/ui/spline_window.cpp',
        'src/ui/generation_controls.cpp', 'src/ui/cell_inspector.cpp', 'src/ui/minimap.cpp',
    )
endif
