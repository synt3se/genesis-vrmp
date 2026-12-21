project('genesis', 'cpp',
        version : '0.1.0',
        meson_version : '>=1.3.0',
        default_options : ['cpp_std=c++20', 'warning_level=3', 'buildtype=debugoptimized'])

if meson.get_compiler('cpp').get_argument_syntax() != 'gcc'
    error('Needs GCC or Clang: the determinism flags are specified in their syntax.')
endif
add_project_arguments('-ffp-contract=off', '-fno-fast-math', language : 'cpp')

third_inc = include_directories('third_party', is_system : true)
sdl3_dep = dependency('sdl3', version : '>=3.4.0', required : get_option('gui'))

subdir('libgenesis')
subdir('app')

if sdl3_dep.found()
    subdir('assets/terrain')
    subdir('assets/map-symbols')
    subdir('third_party')
    executable('genesis', app_sources, include_directories : app_private_inc,
               dependencies : [genesis_dep, imgui_dep])
endif

test('model', executable('model_tests', 'libgenesis/tests/main.cpp', 'libgenesis/tests/generation_test.cpp',
                         'libgenesis/tests/incremental_test.cpp', 'libgenesis/tests/climate_test.cpp',
                         'libgenesis/tests/sea_level_test.cpp', 'libgenesis/tests/terrain_test.cpp',
                         'libgenesis/tests/hydrology_test.cpp', 'libgenesis/tests/settlements_test.cpp',
                         'libgenesis/tests/roads_test.cpp',
                         include_directories : third_inc, dependencies : genesis_dep))
test('app', executable('app_tests', app_test_sources, app_tested_sources,
                       include_directories : [app_private_inc, third_inc], dependencies : app_test_deps))
