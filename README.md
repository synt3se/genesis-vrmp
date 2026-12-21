# Genesis

Генератор строит рельеф, водоёмы, реки, климат, биомы, участки ресурсов, поселения и дороги по заданному seed.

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

