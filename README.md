# Genesis

Генератор строит рельеф, водоёмы, климат, реки и биомы по заданному seed. Также генерируются ресурсы и деревни. Торговля и дороги зависят от потребностей деревень и доступных ресурсов.

## Building

Dependencies:

- Run-time
  - SDL3 3.4 or newer
- Build-time
  - Clang or GCC
  - Git
  - Meson
  - Ninja

```sh
git submodule update --init -- third_party/imgui
meson setup build
meson compile -C build
```

To build the model library on its own:

```sh
meson setup build-model -Dgui=disabled
meson compile -C build-model libgenesis
```

To test:

```sh
meson test -C build 
```

## Developing

- `libgenesis/` contains the world model and the generation graph.
- `app/` contains the SDL3 and Dear ImGui interface, map rendering, snapshot loader, and input handling.

