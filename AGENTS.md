# AGENTS.md

JoyEngineECS (JoyECS) — an ECS-architecture game engine: C++20 core (`joyecs` library + `jedriver` executable) with Woolang (`.wo`) as the scripting language. The editor and most high-level engine features are themselves written in Woolang. Docs (README, `doc/`) are bilingual Chinese/English.

## Layout

- `src/` — engine core C++ (`jeecs_*.cpp/.hpp`); graphic API impls `jeecs_graphic_api_impl_{dx11,opengl3,vk120,metal,none}.cpp` with matching imgui backends; core systems in `jeecs_core_*_system.hpp`.
- `include/jeecs/` — per-domain public headers (`version/prefix/core/logging/typing/ecs/clock/file/cache/animation/module/debug/graphic/gui/io/audio/tilemap` for the C API, `basic/game/math/graphic/components/ray/entry/engine` for the C++ layer; `graphic.hpp` and `io.hpp` hold both the C API and the C++ wrappers of their domains). All C-API (`JE_API`, `extern "C"`) declarations live there; `include/jeecs.hpp` is only an `#error` migration stub. Consumers include the specific headers they need — do not re-unify them into one umbrella header.
- `driver/` — `jedriver` executable entry (`main.cpp` → `jeecs::game_engine_context::loop()`).
- `je/` — engine-side Woolang runtime scripts (typeinfo/ECS/gui/towoo bindings; `extern("libjoyecs", "func")` binds C-API into Woolang).
- `builtin/` — built-in Woolang content shipped with the engine, including the whole editor (`builtin/editor/main.wo`).
- `pkg/` — woolang packages installed by baozi; dependencies declared in root `baozi.toml` (some sources under `3rd/pkg`).
- `module/` — optional native engine modules; directory named `<name>.je4module` with a `CMakeLists.txt`, auto-discovered and static-linked.
- `3rd/` — git submodules (self-hosted at `git.cinogama.net` — run `git submodule update --init --recursive` after clone) plus `3rd/pkg` woolang package sources.
- `script/prebuild/` — Woolang prebuild script executed automatically during CMake configure: copies pkg/builtin/license files and generates the extern-binding glue headers `src/jeecs_extern_library_*.hpp` (wo-api / static pkgs / static modules) for static linking. Shader wrap code is generated lazily at first shader load (`_jegl_load_shader_source_impl`), not here.
- `doc/capi/` — C-API reference; read before changing any core boundary.
- `build/` — CMake binary/output dir; `out/` is git-ignored scratch. `android/`, `ios/`, `webgl/` hold platform projects.

## Build

Requires a C++20 compiler, CMake ≥ 3.17.2, and `baozi` on PATH (`baozi.bat` on Windows). CMake configure automatically runs `baozi install` and `baozi run ./prebuild.wo` — both must succeed or configure fails. Set `-DJE4_INSTALL_PKG_BY_BAOZI_WHEN_BUILD=OFF` to skip package install.

Windows (matches CI and CMakeSettings presets — DX11 + OpenGL + Vulkan, shared core, static pkgs):

```shell
git submodule update --init --recursive
cmake -B build -A x64 -DJE4_ENABLE_DX11_GAPI=ON -DJE4_ENABLE_OPENGL330_GAPI=ON -DJE4_ENABLE_VULKAN120_GAPI=ON
cmake --build build --config=RELWITHDEBINFO --target jedriver --parallel
```

Key CMake options:
- Graphic API toggles: `JE4_ENABLE_{DX11,OPENGL330,OPENGLES300,WEBGL20,VULKAN120,METAL}_GAPI`. OpenGL 3.3, OpenGLES 3.0 and WebGL 2.0 are mutually exclusive (ImGui limitation); DX11/Vulkan/Metal combine freely with them.
- `JE4_STATIC_LINK_MODULE_AND_PKGS`, `JE4_BUILD_SHARED_CORE`, `JE4_ENABLE_SHADER_WRAP_GENERATOR` (glslang + spirv-cross), `JE4_ENABLE_WIN32_CONSOLE`.
- `jedriver` is a WIN32 GUI app (no console) unless `JE4_ENABLE_WIN32_CONSOLE=ON`.

There is no unit-test infrastructure; `script/prebuild/test/test_prebuild.wo` only tests the prebuild script. CI (`.gitlab-ci.yml`) is the build-correctness gate for Linux/macOS/Windows.

## Architecture rules

- The engine core interacts with the outside only through the C-API to avoid compile firewalls — everything else is a wrapper over it. New engine functionality exposed externally must be a `JE_API` function in the matching `include/jeecs/<domain>.hpp`, not a C++ class API.
- C-API naming: `je_<domain>_<subject...>_<action>` — domain first, subject path broad→small, action last (e.g. `je_cache_file_load`, `je_tilemap_layer_texture_get`). Pure noun accessors keep their noun form (`je_tilemap_layer_z`); `je_gui_*`/`wojeapi_*` are the Woolang binding layer and are not covered by this convention.
- C-API type naming: canonical declarations are `je_<domain>_<subject...>_t` (e.g. `je_game_entity_t`, `je_gl_shader_t`); every canonical type also has a PascalCase alias `je_<DomainSubject>` (e.g. `je_GameEntity`, `je_GlShader`). Named nested types are declared at global scope, never inside another type; split-out unscoped enums prefix their enumerators with `JE_<DOMAIN>_...` (e.g. `JE_GL_TEXTURE_FORMAT_RGBA`).
- Graphic work goes through the abstraction in `jeecs_graphic_api_interface.hpp`; a new backend means a new `jeecs_graphic_api_impl_*.cpp` plus an imgui backend file.
- openal-soft must stay a **shared** library (LGPL compliance) — never static-link it.
- Woolang ↔ C++: C side implements `wojeapi_*` functions in the per-module `src/jeecs_*_woolang_api.cpp` files (`basic/file/ecs/typeinfo/input/graphic/audio/editor/gui/tilemap`; towoo bindings live in `src/jeecs_woolang_towoo_script_basic.cpp`); Woolang side declares them with `extern("libjoyecs", ...)` (see `je/typeinfo.wo`).

## C/C++ style rules

Hard rules for all C/C++ code (core, `include/jeecs/`, `driver/`, `module/`, graphic API impls):

1. **No default parameters.** Express optional behavior with overloads or separate functions instead.
2. **Null-capable interfaces must be marked.** A parameter designed to accept null gets `/* OPTIONAL */` before its type: `void attach(/* OPTIONAL */ je_entity_t* parent);`. A return value that can be null is marked the same way: `/* OPTIONAL */ je_mesh_t* find_mesh(const char* name);`. If null is allowed only under special circumstances, add a comment explaining why.
3. **Null is the exception, not the default.** Do not design interfaces to accept/return null pointers unless there is a real need.
4. **No defensive code.** Never null-check, validate, or silently fall back for parameters that are non-null by contract; `assert` is the maximum allowed. Contract violations should fail loudly in development, not be masked.

These rules govern code being written or modified; do not mass-refactor existing code to comply unless explicitly asked.

## Woolang work

Use the locally available skills `woolang-script` (writing/fixing `.wo` code), `woolang-baozi` (package management), and `woolang-c-api` (C API / native module integration) for `.wo` and binding work. Packages are managed with baozi (`baozi.toml`, lockfile `baozi.lock.toml`); `no_compile = true` at root — this repo is not itself compiled as a woolang package.

Syntax-check `.wo` code with `baozi check` — compilation only, the script is NOT executed:

- **cwd must be the baozi project directory** (baozi operates on the manifest in the cwd): `cd` into the project first, then run `baozi check [script]` there.
- `baozi check <script>` checks the given script; without arguments it checks the project's default `<name>.wo`.
- It runs `install` and `compile` first (failures there are only warnings), prepares the lock-pinned woolang×woort toolchain, then invokes woolang with `--check --woolang-ignore-not-found-extern-func 1 --woort-enable-jit 0 --woort-halt-panic-vm 1`. Missing extern (native) function definitions are ignored, so `extern("libjoyecs", ...)` bindings check fine outside the engine.
- Exits non-zero when errors are found. Always run this after writing or editing woolang code to catch errors early — do not guess syntax.

## Conventions

- Sources are UTF-8; MSVC builds pass `/utf-8`.
- **Enum enumerators are `UPPER_SNAKE_CASE`** in both C++ and Woolang engine code (e.g. `JE_LOG_WARNING`, `WindowsAttribute::NO_TITLE_BAR`). Woolang bindings of C/ImGui enums drop the source prefix.
- Commits follow Conventional Commits with scopes, e.g. `fix(ui): ...`, `feat(graphic): ...`, `refactor(editor): ...`.
