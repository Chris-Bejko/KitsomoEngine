# KitsomoEngine

KitsomoEngine is a Unity-style game engine experiment written in C++ with an entity-component (OOP) approach. It started as a personal learning project and has grown into a small editor-style engine with a scene-based workflow, custom editor tools, and a modular component system.

The goal of the project is to explore what it feels like to design, architect and build a lightweight engine with familiar concepts such as entities, components, scenes, prefabs, and an in-editor workflow without needing a full production pipeline.

## Inspiration

This project was also heavily influenced by the game I made as a remake of [Color Bullets](https://kitsomo.itch.io/color-bullets). That game became a practical guide for which engine features were worth building next, especially around scene editing, gameplay tooling, object interaction, and editor usability.

## What it includes

- Unity-inspired editor layout with panels for entities, inspector, console, and scenes
- Entity-component style architecture for organizing gameplay logic and data
- Scene management with save/load support and scene-based editing
- Project-style workflow with folder-based project organization
- Prefab creation and prefab loading
- Inspector-driven component editing
- Transform tools and gizmo support for scene manipulation
- Drag-and-drop interaction for entities and scene objects
- Command-based editing with undo/redo support
- Play mode that restores the editor scene (including unsaved edits) when you stop
- Fixed-timestep physics (60 Hz) with rigidbodies, triggers and collision callbacks
- Uniform-grid broadphase collision with box, circle and polygon colliders
- C++ gameplay scripts compiled into a DLL and hot reloaded while the editor runs
- Audio support through SFML
- Input handling and camera systems
- Basic gameplay UI elements for editor-driven playtesting
- Versioned JSON scene and prefab format with typed values; older files are migrated on load
- Asset references (textures, sounds, prefabs) are stored relative to the project, so scenes work wherever the project or an exported game lives
- Export to a standalone game from inside the editor (the game ships without any editor code)
- Unit tests and CI on every pull request, plus a headless project check that loads, plays and exports a real project

## Architecture

The engine is split into two halves, enforced by the build:

| | Contains | Used by |
|---|---|---|
| **Core** (`ECSEngineCore.dll`) | Entities, components, systems, fixed-timestep physics and collision, serialization and the scene format, assets, scenes and prefabs, loading the game's script DLL, `RuntimeApp` (the exported game's loop) | The editor, the exported game, and the game's scripts |
| **Editor** (linked into the editor executable) | ImGui, dialogs, inspector field drawers, gizmos, undo/redo, project explorer, exporter, `EditorApp` (play/pause/stop, selection, editor camera, hot reload) and the scene tools | The editor only |

Editor code lives only in `Editor/`, `Dialogs/`, `ProjectExplorer/`, `Commands/` and `imgui/`; every other folder is Core. Core is compiled without ImGui or any editor include folder, so core code cannot depend on the editor; the exported game and project scripts link Core only.

- **`Engine`** (Core) is the world: window, entities, scene load/save, the scripts DLL and the gameplay step.
- **`EditorApp`** (Editor) drives it in the editor: the editor loop, Play/Stop (snapshots the scene on Play and restores it on Stop), selection and dragging, the editor camera, and script hot reload.
- **`RuntimeApp`** (Core) drives it in the exported game: open the project next to the executable, load the startup scene, play until the window closes. The exporter's generated `main()` is just the game's name and startup scene plus `RuntimeApp::Run()`, so engine fixes reach a game without regenerating it. `--frames N --hidden` runs it headless for smoke tests.
- **Game scripts** are C++ components compiled into `GameScripts.dll`. The editor builds and hot-reloads it; the exported game loads the prebuilt DLL. Scripts are rebuilt from clean whenever the engine DLL changes, so a script never runs against a newer engine it wasn't compiled for.
- **Exports are Release by default**: the exporter builds the engine core and the scripts in Release (Debug and Release can't be mixed across DLLs on MSVC), then the game; untick "Release build" for a debuggable export. Release exports ship the Visual C++ runtime next to the game, and the build files are removed afterwards, so the folder is just the game. The editor and exported games use vsync (`--no-vsync` turns it off in a game).
- **References to other entities use `Handle<T>`** (`Handle<Entity>`, `Handle<GameManager>`, ...). Every entity and component gets an instance ID that is never reused; a handle stores that ID, so once its target is destroyed it reads as `nullptr` instead of dangling. `Field()` saves handles (and `std::vector<Handle<T>>` lists) exactly like raw pointers, so switching a member to a handle keeps existing scenes working.
- **Editor extensions are registries keyed by type name**: `FieldDrawerRegistry` (how a serialized field is drawn) and `ComponentInspectorRegistry` (extra inspector UI for a component), so components themselves contain no ImGui.

## What it does not include, but might be added  
- Proper File explorer navigation in-engine -> Currently being done on Build Pipeline branch
- A scripting language & Hot reloading of it -> No scripting language yet, but Hot Reloading is officially a thing, though it can probably be better
- ~~Unity-style building (from inside the engine)~~ -> Done: the toolbar's Export button builds a standalone game, Release by default (Debug optional).
- Cursor state update -> Blocking events like hot reloading now just freeze the game. It would be nice to be able to set a "Loading" cursor. imgui/sfml probably has something there. 

## What can be improved   
I am aware that potential employers and recruiters might be looking at this page, and the code is clearly not perfect.
- One thing that bothers me is how I approached drawing all the ImGui windows. I made one file , imguiHandler.cpp, and just started adding to it. This could be refactored to feature a more abstract and object oriented approach, making it easy for users to also make their own dialogs easily. -> Almost fixed, dialogs are separate now, but they are blocked on editor game mode :D.
- ~~Entities is responsible for drawing the serialized components on the inspector.~~ -> Fixed. Serialized fields are now data only (typed JSON in, typed JSON out), and the inspector draws them through a `FieldDrawerRegistry` keyed by field type. Custom field types can register their own drawer, and the serialization code no longer depends on ImGui.
- ~~The editor and the exported game share one `Engine` class, switched by an `isEngine` flag.~~ -> Fixed. Editor state moved into `EditorApp`, components lost their editor code, the build is split into a Core DLL with no ImGui and an Editor library, and the exported game runs its own small `RuntimeApp` (see [Architecture](#architecture)).
- ~~Scripts hold raw pointers to other entities (e.g. an enemy keeping a pointer to the game manager), which dangle once the target is destroyed.~~ -> Fixed with `Handle<T>` (see [Architecture](#architecture)); Color Bullets' scripts use it for every cross-entity reference. Raw pointers still work, for a script's own components.
- To be continued (But if you are a recruiter, feel free to ask me about my design decisions :).)

## Tech stack

- C++17
- SFML for rendering, windowing, input, and audio
- ImGui for the editor interface
- CMake for building

## Build

The project is built with CMake and MSVC (Visual Studio 2022; the bundled SFML libraries are MSVC builds). From the project root:

```bash
cmake --preset all
cmake --build --preset all
```

Run the tests with:

```bash
ctest --test-dir build -C Debug                   # everything (on Linux: ctest --preset linux)
ctest --test-dir build -C Debug -L unit           # unit tests only
ctest --test-dir build -C Debug -L integration    # integration tests
ctest --test-dir build -C Debug -LE slow          # all but the slow ones
```

- **Unit tests** (`Tests/TestSuite.cpp`) test single classes, without SFML or the engine library.
- **Integration tests** run the real engine, each in its own process: entities and components (`Tests/IntegrationSuite.cpp`), and the headless engine with a throwaway project (`Tests/EngineIntegrationTests.cpp`: scenes, prefabs, play mode, physics, collisions, destruction). The engine ones (label `engine`) open a hidden window, so they need a display; CI runs them under `xvfb-run`.
- **Hot reload** (`Tests/HotReloadIntegrationTests.cpp`, label `slow`) copies `Tests/Fixtures/HotReloadProject`, compiles its script, then edits and reloads it, including a compile error. It needs Python 3 and takes ~15 s.

To add an integration test, write `INTEGRATION_TEST(Name) { ... CHECK(...); }` in one of those files and add `add_engine_integration_test(Name ...)` to `CMakeLists.txt`.

### Linux (work in progress)

The Linux port is underway: the editor, the unit tests and the project check build, scripts compile and load, and Debug and Release exports run. Install a compiler, CMake, Ninja, Python 3 and SFML's build dependencies (Debian/Ubuntu shown), then use the `linux` preset:

```bash
sudo apt install cmake g++ ninja-build libx11-dev libxrandr-dev libxcursor-dev libxi-dev \
  libudev-dev libgl1-mesa-dev libfreetype-dev libopenal-dev libflac-dev libvorbis-dev
cmake --preset linux
cmake --build --preset linux
ctest --preset linux
build/Debug/ECSEngineProjectCheck "Projects/Color Bullets"   # same options as on Windows
```

An exported Linux game ships the engine, its scripts and SFML next to the executable; players need SFML's own dependencies (OpenAL, FreeType, FLAC, Vorbis, X11), which most desktop distros have.

The engine needs SFML 2.6, which distros such as Ubuntu 26.04 no longer package (they ship SFML 3, whose API is incompatible), so CMake downloads and builds SFML 2.6.2 the first time it configures.

Check a real project headlessly (from the engine root). It builds the project's scripts, loads and round-trips every scene and prefab, presses Play and clicks every in-game UI button, and with `--export` also exports and builds the standalone game, then runs it for 120 frames and checks it exits cleanly:

```bash
build/Debug/ECSEngineProjectCheck.exe "Projects/Color Bullets"
build/Debug/ECSEngineProjectCheck.exe "Projects/Color Bullets" --export some/empty/folder          # Release export
build/Debug/ECSEngineProjectCheck.exe "Projects/Color Bullets" --export some/empty/folder --debug  # Debug export
```

## Notes

This engine is still experimental and evolving. It is being developed as a learning project and a playground for editor workflows, OOP design, gameplay tooling, and engine architecture ideas.
