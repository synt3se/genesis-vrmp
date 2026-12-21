app_private_inc = include_directories('src')
app_tested_sources = files('src/visual_map.cpp', 'src/terrain_cache.cpp', 'src/scrolling_window.cpp', 'src/snapshot.cpp', 'src/spline_state.cpp',
                           'src/settings.cpp', 'src/settings_file.cpp',
                           'src/cartography/map_image.cpp', 'src/cartography/terrain_assets.cpp',
                           'src/cartography/resource_areas.cpp', 'src/cartography/rivers.cpp',
                           'src/cartography/settlements.cpp', 'src/render/terrain_3d.cpp')
app_test_sources = files('tests/main.cpp', 'tests/visual_map_test.cpp', 'tests/terrain_cache_test.cpp',
                         'tests/spline_state_test.cpp', 'tests/settings_test.cpp',
                         'tests/redraw_test.cpp', 'tests/render/terrain_3d_test.cpp',
                         'tests/cartography/map_image_test.cpp', 'tests/cartography/terrain_assets_test.cpp',
                         'tests/cartography/resource_areas_test.cpp', 'tests/cartography/rivers_test.cpp',
                         'tests/cartography/settlements_test.cpp')
app_test_deps = [genesis_dep]

if sdl3_dep.found()
    app_tested_sources += files('src/render/camera.cpp', 'src/render/load_terrain_assets.cpp',
                                'src/render/resource_icons.cpp')
    app_test_sources += files('tests/render/camera_test.cpp', 'tests/render/load_terrain_assets_test.cpp',
                              'tests/render/resource_icons_test.cpp')
    app_test_deps += sdl3_dep

    app_sources = app_tested_sources + files(
        'src/main.cpp', 'src/app.cpp', 'src/render/map_view.cpp',
        'src/ui/window.cpp', 'src/ui/sidebar.cpp', 'src/ui/spline_editor.cpp', 'src/ui/settings_dialog.cpp',
        'src/ui/generation_controls.cpp', 'src/ui/cell_inspector.cpp', 'src/ui/minimap.cpp',
    )
endif
