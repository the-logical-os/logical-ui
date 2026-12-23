# logical-ui

Reusable pure C++20 UI library on top of **Cairo + PangoCairo** — Material 3 Expressive
drawing primitives, widgets, text layout, Markdown and LaTeX math rendering.
No Qt, no GTK. Used by Logical OS components such as `logical-ai`.

**Full API reference: [API.md](API.md)** — everything needed to use the library without reading its sources.

## Build & install

```bash
cmake -B build -G Ninja -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
sudo cmake --install build
```

Installs `liblogical-ui.so`, headers in `include/logical-ui/`, `logical-ui.pc`
and a CMake package in `lib*/cmake/logical-ui/`.

## Usage

CMake:

```cmake
find_package(logical-ui 1 REQUIRED)
target_link_libraries(my-app PRIVATE logical-ui::logical-ui)
```

pkg-config:

```bash
c++ -std=c++20 main.cpp $(pkg-config --cflags --libs logical-ui)
```

```cpp
#include <logical-ui/LogicalUI.hpp>
```
