project('genesis', 'cpp',
        version : '0.1.0',
        meson_version : '>=1.3.0',
        default_options : ['cpp_std=c++20', 'warning_level=3', 'buildtype=debugoptimized'])

cpp = meson.get_compiler('cpp')

if cpp.get_argument_syntax() != 'gcc'
    error('Needs GCC or Clang: the determinism flags are specified in their syntax.')
endif
add_project_arguments('-ffp-contract=off', '-fno-fast-math', language : 'cpp')

# is_system: предупреждения из чужих заголовков не смешиваются с нашими
third_inc = include_directories('third_party', is_system : true)

subdir('libgenesis')
sdl3_dep = dependency('sdl3', version : '>=3.4.0', required : get_option('gui'))

subdir('app')

if sdl3_dep.found()
    subdir('assets/terrain')
    subdir('assets/map-symbols')
    imgui_inc = include_directories('third_party/imgui', 'third_party/imgui/backends', is_system : true)
    imgui_lib = static_library('imgui',
                               files('third_party/imgui/imgui.cpp', 'third_party/imgui/imgui_demo.cpp',
                                     'third_party/imgui/imgui_draw.cpp', 'third_party/imgui/imgui_tables.cpp',
                                     'third_party/imgui/imgui_widgets.cpp',
                                     'third_party/imgui/backends/imgui_impl_sdl3.cpp',
                                     'third_party/imgui/backends/imgui_impl_sdlrenderer3.cpp'),
                               include_directories : imgui_inc,
                               dependencies : sdl3_dep,
                               override_options : ['warning_level=0'])
    imgui_dep = declare_dependency(link_with : imgui_lib, include_directories : imgui_inc)

    executable('genesis', app_sources,
               include_directories : app_private_inc,
               dependencies : [genesis_dep, sdl3_dep, imgui_dep])
endif

model_tests = executable('model_tests', files('libgenesis/tests/main.cpp', 'libgenesis/tests/road_crossings_test.cpp'),
                         include_directories : third_inc, dependencies : genesis_dep)
test('model', model_tests)

app_tests_sources = files('app/tests/main.cpp', 'app/tests/cartography/elevation_map_test.cpp',
                          'app/tests/render/water_layer_test.cpp', 'app/tests/cartography/biome_transition_test.cpp')
app_tests_deps = [genesis_dep]
if sdl3_dep.found()
    app_tests_sources += files('app/tests/render/camera_test.cpp')
    app_tests_deps += sdl3_dep.partial_dependency(compile_args : true, includes : true)
endif
app_tests = executable('app_tests', app_tests_sources, app_tested_sources,
                       include_directories : [app_private_inc, third_inc], dependencies : app_tests_deps)
test('app', app_tests)
