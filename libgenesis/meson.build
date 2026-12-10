genesis_inc = include_directories('include')
genesis_lib = static_library('libgenesis',
                             files('src/test_world.cpp', 'src/visual_map.cpp', 'src/road_crossings.cpp'),
                             name_prefix : '',
                             include_directories : [genesis_inc, third_inc])
genesis_dep = declare_dependency(link_with : genesis_lib, include_directories : genesis_inc)
