genesis_inc = include_directories('include')
genesis_lib = static_library('libgenesis',
                             'src/generation.cpp', 'src/pipeline.cpp', 'src/causal_log.cpp',
                             'src/noise.cpp', 'src/terrain.cpp', 'src/water_bodies.cpp',
                             'src/atmosphere.cpp', 'src/site.cpp', 'src/biomes.cpp',
                             'src/hydrology.cpp', 'src/rng.cpp', 'src/resources.cpp',
                             'src/settlements.cpp', 'src/trade.cpp',
                             name_prefix : '',
                             include_directories : [genesis_inc, third_inc],
                             # Хеш решётки FastNoiseLite использует переполнение 32-битных чисел.
                             cpp_args : ['-fwrapv'])
genesis_dep = declare_dependency(link_with : genesis_lib, include_directories : genesis_inc)
