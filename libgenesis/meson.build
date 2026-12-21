genesis_inc = include_directories('include')
threads_dep = dependency('threads')
genesis_lib = static_library('libgenesis',
                             'src/generation.cpp', 'src/cell_workers.cpp', 'src/terrain.cpp',
                             'src/climate.cpp', 'src/water_bodies.cpp',
                             'src/hydrology.cpp', 'src/scrolling_hydrology.cpp',
                             'src/settlements.cpp', 'src/roads.cpp', 'src/supply.cpp',
                             name_prefix : '',
                             dependencies : threads_dep,
                             include_directories : [genesis_inc, third_inc],
                             # Хеш решётки FastNoiseLite использует переполнение 32-битных чисел.
                             cpp_args : ['-fwrapv'])
genesis_dep = declare_dependency(link_with : genesis_lib, include_directories : genesis_inc,
                                 dependencies : threads_dep)
