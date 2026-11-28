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
enum EngineState
{
    Running,
    PlayMode,
    Paused
};

class Engine
{
public:
    // ---- What mode are we in? ------------------------------------------------
    // (Replaces the old public `isEngine` flag, which mixed three questions.)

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

    bool pendingRecompile = false;

    Engine();
    ~Engine();

    // Asks the main loop to stop. Teardown happens in Shutdown().
    void Quit();
    void Init();

    // For tools and tests: the world without the editor UI. A hidden window
    // (textures need a GL context), no ImGui, no dialogs. Pair with Shutdown().
    void InitHeadless();

    // Tears the engine down in a defined order. Call once after the main loop
    // exits (editor and runtime). Safe to call more than once.
    void Shutdown();

    void Render();

    void Update();

    void Events();

    void Spawn(Entity *entity);

    size_t GetTotalEntities();

    void Save(const std::string &fileName);

    bool Load(std::string fileName = "saveFile.txt");

    void Reset();

    void RemoveEntity(Entity *entity);

    static Engine &get();
    
    EngineState GetCurrentState();

    void SetEngineState(EngineState engineState);

    bool IsRunning();

    sf::RenderWindow &GetWindow();

    EntityManager *GetManager();

    bool DraggingEntity();

    std::string GetDraggedEntity();

    void TriggerDragging(std::string newDragged);

    void ClearInspector();

    void SetView(sf::View &view);

    sf::FloatRect GetView();

    void SavePrefab(Entity *entity);
    bool LoadPrefab(std::string prefabName);
    float GetDt() { return dt; }

    // Fixed physics tick (seconds). fixedUpdate() and collisions run at this
    // rate regardless of frame rate.
    float GetFixedDeltaTime() const { return fixedTimestep.GetStep(); }
    void SetFixedDeltaTime(float seconds);

    // How far (0..1) the current frame is between the last physics step and
    // the next one. Used for render interpolation.
    float GetFixedAlpha() const { return fixedTimestep.Alpha(); }
    void UpdateEditorCamera(float dt);
    void RegisterComponents();
    // Creates the entities and returns them (in input order).
    std::vector<Entity *> SpawnEntities(const std::vector<SerializedEntity> &entities);
    std::vector<SerializedEntity> ParseFile(const std::string &fileName);

    Entity *SpawnPrefab(const Prefab &prefab, Vector2F position);
    Entity *SpawnPrefab(const std::string &prefabName, Vector2F position);
    void FocusOnEntity(Entity *entity);
    bool IsLoading() { return loading; }
    void TriggerGameOver();
    void ProcessDestroyQueue();
    void QueueDestroyChildren(Entity *e);

    void QueueDestroy(const std::string& guid);
    bool OpenProject(const std::string &projectPath);
    void OpenProject(const OpenProjectEvent& event);
    bool ReloadProjectScripts();
    void RequestScriptRecompile();
    void PrepareForProjectModuleUnload();

    //Build Pipeline:
    void InitRuntime(
        const std::string& projectRoot,
        const std::string& startupScene);


    void UpdateRuntime();
    void RenderRuntime();

    void Draw(Sprite *sprite);
private:
    AppMode appMode = AppMode::Editor;
    bool playing = false;

    void ProcessHotReloading();

    // One gameplay frame: N fixed steps (fixedUpdate + collisions), then the
    // variable update. Shared by editor play mode and the runtime.
    void StepGameplay(float frameDt);
    void ResetFixedTimestep() { fixedTimestep.Reset(); }

    // 60 Hz physics, at most 5 steps per frame (see FixedTimestep).
    FixedTimestep fixedTimestep{1.f / 60.f, 5};
    std::vector<SerializedEntity> SnapshotScene();

    // The edit-mode scene as it was when Play was pressed; restored on Stop so
    // play-mode changes (and unsaved edits) survive. See SetEngineState/Reset.
    std::vector<SerializedEntity> playSnapshot;
    bool hasPlaySnapshot = false;
    std::string playSelectedGUID;

    // In-memory scene kept across a script reload (see ReloadProjectScripts).
    std::vector<SerializedEntity> reloadSnapshot;
    bool reloadSnapshotPending = false;

    bool editorDragging = false;
    std::string openProject = "";
    sf::Vector2f editorDragStart;
    EngineState currentState;
    EngineState previousState;
    // Owned. Shutdown() destroys these explicitly in a defined order, so
    // member declaration order does not matter.
    std::unique_ptr<EntityManager> manager;
    bool isRunning = false;
    bool isShutDown = false;
    bool imguiInitialized = false;
    std::unique_ptr<sf::RenderWindow> window;
    sf::Clock deltaClock;
    float dt = 1.f;
    std::vector<std::string> destroyQueue;
    std::string focusTargetName = "";
    float focusSpeed = 5.f;

    bool entitiesAwaken;

    std::string draggedEntity = "";
    std::unordered_map<std::string, ComponentFactory> componentRegistry;
    bool loading = false;
    bool isGameOver = false;
    bool recompileRequested = false;
    std::unique_ptr<ProjectModuleLoader> projectModuleLoader;

    void SubscribeEvents();
};
