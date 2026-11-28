#pragma once
#include "EntityManager.h"
#include "InputSystem.h"
#include <SFML/Graphics.hpp>
#include <functional>
#include <memory>
#include "Vector2.h"
#include "Events.h"
#include "SerializedComponent.h"
#include "SerializedEntity.h"
#include "Prefab.h"
#include "FixedTimestep.h"
class ProjectModuleLoader;
class Sprite;
using ComponentFactory = std::function<void(Entity *, const SerializedComponent &)>;
constexpr int SCREEN_WIDTH = 1280;
constexpr int SCREEN_HEIGHT = 720;

// The world: window, entities, scenes and prefabs, the scripts DLL, and the
// gameplay step. Shared by the editor (EditorApp drives it) and the exported
// game (RuntimeApp drives it).
//
// Editor-only state (play/pause/stop, selection, dragging, editor camera,
// hot reload, ImGui) lives in EditorApp, not here.
class Engine
{
public:
    // ---- What mode are we in? ------------------------------------------------

    // Which program this is. Fixed for the lifetime of the process.
    enum class AppMode
    {
        Editor,
        Runtime // the exported game
    };
    AppMode GetAppMode() const { return appMode; }
    bool IsEditorApp() const { return appMode == AppMode::Editor; }

    // Gameplay is simulating: editor Play mode, or always in the exported game.
    bool IsPlaying() const { return playing; }

    // Editor tools (gizmos, collider outlines, entity icons) are visible:
    // the editor, while not playing.
    bool ShowEditorTools() const { return IsEditorApp() && !playing; }

    Engine();
    ~Engine();

    static Engine &get();

    // ---- Lifetime ---------------------------------------------------------------

    // Window + world (systems, entity manager, scenes, assets, components).
    void InitCore(const std::string &windowTitle, unsigned frameLimit, bool visible = true);

    // For tools and tests: the world with a hidden window (textures need a GL
    // context), no editor UI. Pair with Shutdown().
    void InitHeadless();

    // Tears the world down in a defined order. Call once after the main loop
    // exits (editor and runtime). Safe to call more than once.
    void Shutdown();

    // Asks the main loop to stop. Teardown happens in Shutdown().
    void Quit();
    bool IsRunning();

    // ---- Frame ------------------------------------------------------------------

    // Polls window events: Closed -> Quit(); every event goes to `onEvent`.
    void PollEvents(const std::function<void(const sf::Event &)> &onEvent = {});

    // Measures the time since the last call (clamped), updates GetDt().
    sf::Time TickClock();
    float GetDt() { return dt; }

    // One gameplay frame: N fixed steps (fixedUpdate + collisions), then the
    // variable update, then lateUpdate. Used by editor play mode and the runtime.
    void StepGameplay(float frameDt);

    void DrawWorld();
    void Draw(Sprite *sprite);

    // ---- Play state (driven by EditorApp in the editor) ----------------------------

    // Awake every entity and start simulating.
    void BeginPlay();
    // Pause/resume or stop simulating (no scene changes).
    void SetPlaying(bool value) { playing = value; }

    // Fixed physics tick (seconds). fixedUpdate() and collisions run at this
    // rate regardless of frame rate.
    float GetFixedDeltaTime() const { return fixedTimestep.GetStep(); }
    void SetFixedDeltaTime(float seconds);

    // How far (0..1) the current frame is between the last physics step and
    // the next one. Used for render interpolation.
    float GetFixedAlpha() const { return fixedTimestep.Alpha(); }

    // ---- Window / view ----------------------------------------------------------------

    sf::RenderWindow &GetWindow();

    // Present frames in step with the monitor's refresh: even frame times
    // (smooth movement) and no tearing. Off: the frame limit from InitCore
    // paces frames instead (Windows' sleep makes that uneven by a few ms).
    // (A GPU driver set to force vsync off makes "on" run uncapped.)
    void SetVSync(bool enabled);
    bool IsVSync() const { return vsync; }
    void SetView(sf::View &view);
    sf::FloatRect GetView();

    // ---- Entities ---------------------------------------------------------------------

    EntityManager *GetManager();
    void Spawn(Entity *entity);
    void RemoveEntity(Entity *entity);
    size_t GetTotalEntities();
    void ProcessDestroyQueue();
    void QueueDestroyChildren(Entity *e);
    void QueueDestroy(const std::string &guid);

    // ---- Scenes & prefabs -------------------------------------------------------------

    void Save(const std::string &fileName);
    bool Load(std::string fileName = "saveFile.txt");
    bool IsLoading() { return loading; }
    // Path of the last scene loaded with Load().
    const std::string &GetLoadedScenePath() const { return openProject; }

    // While set, Save() refuses with this reason (e.g. the scene is torn down
    // after a failed script reload and saving would overwrite it). "" clears.
    void SetSaveBlocked(const std::string &reason) { saveBlockedReason = reason; }

    void SavePrefab(Entity *entity);
    bool LoadPrefab(std::string prefabName);
    Entity *SpawnPrefab(const Prefab &prefab, Vector2F position);
    Entity *SpawnPrefab(const std::string &prefabName, Vector2F position);

    std::vector<SerializedEntity> ParseFile(const std::string &fileName);
    // Same, but tells "could not read the file" (false, logged) apart from a
    // file that simply has no entities (true, empty list): an empty scene.
    bool TryParseFile(const std::string &fileName, std::vector<SerializedEntity> &entities);
    // Creates the entities and returns them (in input order).
    std::vector<Entity *> SpawnEntities(const std::vector<SerializedEntity> &entities);
    // The live scene as data (what Save() writes), for in-memory snapshots.
    std::vector<SerializedEntity> SnapshotScene();

    // ---- Project & scripts --------------------------------------------------------------

    // Opens a project and loads its scripts DLL (the editor builds it first).
    bool OpenProject(const std::string &projectPath);
    void RegisterComponents();
    ProjectModuleLoader *GetProjectModuleLoader() { return projectModuleLoader.get(); }
    // Destroys every entity before the scripts DLL is unloaded (their code
    // and vtables live in it).
    void PrepareForProjectModuleUnload();

private:
    // The exported game's program (Runtime/RuntimeApp.h). It is the only thing
    // that switches the mode to Runtime, before the world is created.
    friend class RuntimeApp;

    AppMode appMode = AppMode::Editor;
    bool playing = false;

    void ResetFixedTimestep() { fixedTimestep.Reset(); }

    // 60 Hz physics, at most 5 steps per frame (see FixedTimestep).
    FixedTimestep fixedTimestep{1.f / 60.f, 5};

    std::string saveBlockedReason;
    std::string openProject = "";

    // Owned. Shutdown() destroys these explicitly in a defined order, so
    // member declaration order does not matter.
    std::unique_ptr<EntityManager> manager;
    bool isRunning = false;
    bool isShutDown = false;
    std::unique_ptr<sf::RenderWindow> window;
    unsigned frameLimit = 0;
    bool vsync = false;
    sf::Clock deltaClock;
    float dt = 1.f;
    std::vector<std::string> destroyQueue;

    std::unordered_map<std::string, ComponentFactory> componentRegistry;
    bool loading = false;
    std::unique_ptr<ProjectModuleLoader> projectModuleLoader;
};
