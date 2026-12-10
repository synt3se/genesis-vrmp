imgui_inc = include_directories('imgui', 'imgui/backends', is_system : true)
imgui_lib = static_library('imgui',
    'imgui/imgui.cpp', 'imgui/imgui_demo.cpp', 'imgui/imgui_draw.cpp',
    'imgui/imgui_tables.cpp', 'imgui/imgui_widgets.cpp',
    'imgui/backends/imgui_impl_sdl3.cpp', 'imgui/backends/imgui_impl_sdlrenderer3.cpp',
    include_directories : imgui_inc, dependencies : sdl3_dep, override_options : ['warning_level=0'],
)
imgui_dep = declare_dependency(link_with : imgui_lib, include_directories : imgui_inc, dependencies : sdl3_dep)
