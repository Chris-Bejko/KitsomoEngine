#include "EditorApp.h"

#include <fstream>

#include <algorithm>
#include <cmath>

#include "imgui.h"
#include "imgui-SFML.h"

#include "ColliderEditTool.h"
#include "ConsoleManager.h"
#include "DialogManager.h"
#include "Engine.h"
#include "Entity.h"
#include "EventSystem.h"
#include "GizmoSystem.h"
#include "Logger.h"
#include "ProjectModuleLoader.h"
#include "SceneManager.h"
#include "SceneSelectionTool.h"
#include "StatusManager.h"
#include "SystemManager.h"
#include "Transform.h"
#include "UI/UIEventSystem.h"
#include "imguiHandler.h"
#include "BusyCursor.h"

EditorApp &EditorApp::get()
{
    static EditorApp instance;
    return instance;
}

// =====================================================================================
// Lifetime / frame
// =====================================================================================

void EditorApp::Init()
{
    Engine &engine = Engine::get();
    // 1000 is only the fallback when vsync is off; vsync paces the editor
    // (it used to run at up to 1000 FPS, with uneven frame times).
    engine.InitCore("Kitsomo Editor", 1000);
    engine.SetVSync(true);

    if (!ImGui::SFML::Init(engine.GetWindow()))
    {
        LOG_ERROR("Error initializing IMGUI window");
    }
    else
    {
        imguiInitialized = true;
        LOG_INFO("Window initialized");
    }
    ImguiHandler::ApplyEditorStyle();

    // Engine logs go to the editor console.
    Logger::get().SetCallback([](LogLevel level, const std::string &message) {
        ConsoleManager::get().AddToConsole(message, level);
    });

    // The gizmo follows the selection (the core EntityManager only notifies).
    engine.GetManager()->SetSelectionChangedCallback([](Entity *entity) { GizmoSystem::get().SetSelectedEntity(entity); });

    SUBSCRIBE_EVENT(OpenProjectEvent, OpenProject);
}

bool EditorApp::IsRunning() const
{
    return Engine::get().IsRunning();
}

void EditorApp::Events()
{
    Engine &engine = Engine::get();
    engine.PollEvents([&](const sf::Event &event) {
        const bool editing = playState != PlayState::Playing;

        // Ctrl + wheel zooms the editor camera.
        if (editing && event.type == sf::Event::MouseWheelScrolled && sf::Keyboard::isKeyPressed(sf::Keyboard::LControl))
        {
            sf::View view = engine.GetWindow().getView();
            view.zoom(event.mouseWheelScroll.delta > 0 ? 0.9f : 1.1f);
            engine.GetWindow().setView(view);
        }

        // Editor UI input (kept as before: not forwarded while playing).
        if (imguiInitialized && editing)
            ImGui::SFML::ProcessEvent(event);
    });
}

void EditorApp::Update()
{
    Engine &engine = Engine::get();
    if (engine.IsLoading())
        return;

    ProcessHotReloading();
    engine.ProcessDestroyQueue();

    // Measure this frame first, then simulate with it. (Ticking at the end
    // made gameplay move by the PREVIOUS frame's duration, which shows as
    // jitter whenever frame times vary.)
    const sf::Time frameTime = engine.TickClock();
    const float dt = engine.GetDt();
    if (playState == PlayState::Playing)
    {
        if (awakened)
            engine.StepGameplay(dt);
    }
    else
    {
        engine.GetManager()->updateEngine(dt);
        SceneSelectionTool::get().Update(dt);
        ColliderEditTool::get().Update();
        UpdateEditorCamera(dt);
        GizmoSystem::get().Update(dt);
    }

    ImguiHandler::get().Update(frameTime);
    DialogManager::get().Update();
    engine.ProcessDestroyQueue();
    SystemsManager::get().Update();
    StatusManager::get().Update(engine.GetDt());
    UIEventSystem::get().Update();
}

void EditorApp::Render()
{
    Engine &engine = Engine::get();
    sf::RenderWindow &window = engine.GetWindow();

    window.clear();
    engine.DrawWorld();
    SceneSelectionTool::get().Draw();
    ColliderEditTool::get().Draw();
    GizmoSystem::get().Draw();
    if (imguiInitialized)
        ImGui::SFML::Render(window);
    window.display();
}

std::filesystem::path EditorApp::LastSceneFile() const
{
    return SceneManager::get().ResolveProjectPath("Generated/last_scene.txt");
}

void EditorApp::Shutdown()
{
    // Remember the open scene for next time (see OpenProject).
    if (SceneManager::get().HasProjectRoot() && !SceneManager::get().GetCurrentScene().empty())
    {
        std::error_code ec;
        std::filesystem::create_directories(LastSceneFile().parent_path(), ec);
        std::ofstream(LastSceneFile()) << SceneManager::get().GetCurrentScene() << "\n";
    }

    // Editor state first (it points at entities), then ImGui while the window
    // and GL context still exist, then the world.
    ColliderEditTool::get().End();
    SceneSelectionTool::get().Reset();
    GizmoSystem::get().Dispose();
    if (Engine::get().GetManager())
        ClearInspector();

    if (imguiInitialized)
    {
        ImGui::SFML::Shutdown();
        imguiInitialized = false;
    }

    Engine::get().Shutdown();
}

// =====================================================================================
// Play mode
// =====================================================================================

void EditorApp::Play()
{
    Engine &engine = Engine::get();

    if (!awakened)
    {
        // Snapshot the edit-mode scene BEFORE Awake mutates anything.
        playSnapshot = engine.SnapshotScene();
        hasPlaySnapshot = true;
        Entity *selected = engine.GetManager()->GetSelectedEntity();
        playSelectedGUID = selected ? selected->GetGUID() : "";

        engine.BeginPlay();
        awakened = true;
    }
    else
    {
        engine.SetPlaying(true); // resume from Paused
    }

    playState = PlayState::Playing;
}

void EditorApp::Pause()
{
    Engine::get().SetPlaying(false);
    playState = PlayState::Paused;
}

void EditorApp::Stop()
{
    Engine::get().SetPlaying(false);

    // Only a scene that actually entered play mode needs restoring.
    // (Pause -> Stop without ever playing used to reload the scene from disk,
    // throwing away unsaved edits.)
    if (awakened)
    {
        RestoreEditScene();
        awakened = false;
    }

    playState = PlayState::Edit;
}

void EditorApp::RestoreEditScene()
{
    Engine &engine = Engine::get();

    ClearInspector();
    GizmoSystem::get().SetSelectedEntity(nullptr);
    UIEventSystem::get().Clear();
    engine.GetManager()->DestroyAllEntities();

    sf::View view;
    view.setSize(static_cast<float>(engine.GetWindow().getSize().x), static_cast<float>(engine.GetWindow().getSize().y));
    engine.GetWindow().setView(view);

    if (hasPlaySnapshot)
    {
        // Back to exactly what was in the editor when Play was pressed,
        // including edits that were never saved.
        std::vector<Entity *> restored = engine.SpawnEntities(playSnapshot);
        playSnapshot.clear();
        hasPlaySnapshot = false;

        for (Entity *e : restored)
        {
            if (!playSelectedGUID.empty() && e->GetGUID() == playSelectedGUID)
            {
                engine.GetManager()->SetSelectedEntity(e);
                break;
            }
        }
        playSelectedGUID.clear();
        return;
    }

    // No snapshot (should not happen via Play/Stop): fall back to the file.
    const std::string scene = engine.GetLoadedScenePath();
    if (!scene.empty() && !engine.Load(scene))
        LOG_ERROR("Failed to reload scene: ", scene.c_str());
}

// =====================================================================================
// Selection / dragging / camera
// =====================================================================================

void EditorApp::TriggerDragging(const std::string &entityName)
{
    // A collider being shaped in the scene view owns the mouse.
    if (ColliderEditTool::get().IsEditingAny())
        return;
    draggedEntity = entityName;
}

void EditorApp::ClearInspector()
{
    EntityManager *manager = Engine::get().GetManager();
    manager->ClearInspector();
    manager->SetSelectedEntity(nullptr);
    draggedEntity.clear();
}

void EditorApp::FocusOnEntity(Entity *entity)
{
    if (!entity)
        return;
    focusTargetGUID = entity->GetGUID();
    LOG_INFO("Focusing on: ", focusTargetGUID.c_str());
}

void EditorApp::UpdateEditorCamera(float dt)
{
    sf::RenderWindow &window = Engine::get().GetWindow();
    sf::View view = window.getView();

    // Smooth focus (double-click / Entities panel), cancelled by manual input.
    if (!focusTargetGUID.empty())
    {
        const bool userInput = sf::Keyboard::isKeyPressed(sf::Keyboard::Left) ||
                               sf::Keyboard::isKeyPressed(sf::Keyboard::Right) ||
                               sf::Keyboard::isKeyPressed(sf::Keyboard::Up) ||
                               sf::Keyboard::isKeyPressed(sf::Keyboard::Down) ||
                               sf::Mouse::isButtonPressed(sf::Mouse::Middle) || DraggingEntity();

        Entity *target = nullptr;
        if (!userInput)
        {
            for (auto &e : Engine::get().GetManager()->GetEntities())
            {
                if (e->GetGUID() == focusTargetGUID)
                {
                    target = e.get();
                    break;
                }
            }
        }

        if (!target)
        {
            focusTargetGUID.clear();
        }
        else
        {
            const Vector2F worldPos = target->transform->GetWorldPosition();
            const sf::Vector2f diff = sf::Vector2f(worldPos.x, worldPos.y) - view.getCenter();
            const float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y);

            if (dist < 1.f)
                focusTargetGUID.clear();
            else
                view.setCenter(view.getCenter() + diff * focusSpeed * dt);

            window.setView(view);
            return;
        }
    }

    // Arrow keys pan.
    const float speed = 300.f * dt;
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Left))
        view.move(-speed, 0);
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Right))
        view.move(speed, 0);
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Up))
        view.move(0, -speed);
    if (sf::Keyboard::isKeyPressed(sf::Keyboard::Down))
        view.move(0, speed);

    // Middle-drag pans (at half speed).
    if (sf::Mouse::isButtonPressed(sf::Mouse::Middle))
    {
        const sf::Vector2f mousePos = static_cast<sf::Vector2f>(sf::Mouse::getPosition(window));
        if (!cameraDragging)
        {
            cameraDragStart = mousePos;
            cameraDragging = true;
        }
        view.move((cameraDragStart - mousePos) * 0.5f);
        cameraDragStart = mousePos;
    }
    else
    {
        cameraDragging = false;
    }

    // Left-drag on empty space pans (when no entity is being dragged).
    if (sf::Mouse::isButtonPressed(sf::Mouse::Left) && !DraggingEntity())
    {
        const sf::Vector2f mousePos = static_cast<sf::Vector2f>(sf::Mouse::getPosition(window));
        if (!cameraDragging)
        {
            cameraDragStart = mousePos;
            cameraDragging = true;
        }
        view.move(cameraDragStart - mousePos);
        cameraDragStart = mousePos;
    }
    else if (!sf::Mouse::isButtonPressed(sf::Mouse::Middle))
    {
        cameraDragging = false;
    }

    window.setView(view);
}

// =====================================================================================
// Project & hot reload
// =====================================================================================

bool EditorApp::OpenProject(const std::string &projectPath)
{
    Engine &engine = Engine::get();

    // Leaving the current project: drop editor references to its entities.
    ColliderEditTool::get().End();
    SceneSelectionTool::get().Reset();
    if (engine.GetManager())
        ClearInspector();
    if (playState != PlayState::Edit)
    {
        engine.SetPlaying(false);
        playState = PlayState::Edit;
        awakened = false;
        playSnapshot.clear();
        hasPlaySnapshot = false;
    }

    if (!engine.OpenProject(projectPath))
        return false;

    // Editor extras: watch the scripts for hot reload, and open a scene.
    if (ProjectModuleLoader *loader = engine.GetProjectModuleLoader())
        loader->StartWatching(SceneManager::get().GetScriptsDirectory());

    // The scene that was open last time (per project, per user: kept in the
    // gitignored Generated/ folder), else the first one.
    const std::vector<std::string> scenes = SceneManager::get().GetAvailableScenes();
    std::string lastScene;
    {
        std::ifstream in(LastSceneFile());
        std::getline(in, lastScene);
    }
    if (!lastScene.empty() && std::find(scenes.begin(), scenes.end(), lastScene) != scenes.end())
        SceneManager::get().LoadScene(lastScene, SceneLoadMode::Replace);
    else if (!scenes.empty())
        SceneManager::get().LoadScene(scenes.front(), SceneLoadMode::Replace);
    else
        LOG_WARNING("Project has no scenes");

    return true;
}

bool EditorApp::ReloadProjectScripts()
{
    Engine &engine = Engine::get();
    ProjectModuleLoader *loader = engine.GetProjectModuleLoader();
    if (!SceneManager::get().HasProjectRoot() || !loader)
        return false;

    recompiling = true;

    // Snapshot the live scene in memory so unsaved editor changes survive the
    // reload. If a previous reload failed to load its DLL, the scene is already
    // torn down and the pending snapshot is the only good copy, so keep it.
    if (!reloadSnapshotPending)
    {
        reloadSnapshot = engine.SnapshotScene();
        reloadSnapshotPending = true;
    }

    // (If the build succeeds, Engine::PrepareForProjectModuleUnload destroys
    // the entities and drops the selection; the editor tools re-check that
    // their targets still exist. A failed build keeps the scene and selection.)
    bool rebuilt = false;
    {
        BusyCursor busy(&engine.GetWindow());
        rebuilt = loader->RebuildProjectModule(SceneManager::get().GetProjectRootPath());
    }
    if (!rebuilt)
    {
        recompiling = false;

        if (loader->HasLoadedModule())
        {
            // Compile failed before anything was unloaded: the scene is intact.
            reloadSnapshot.clear();
            reloadSnapshotPending = false;
        }
        else
        {
            // Old DLL unloaded but the new one failed to load. Drop factories
            // that point into the unloaded DLL; keep the snapshot for next time.
            engine.RegisterComponents();
            engine.SetSaveBlocked("scripts failed to load. Fix the scripts so the scene can be restored first.");
            LOG_ERROR("Script module failed to load. The scene will be restored after the next successful "
                      "reload; saving is disabled until then.");
        }
        return false;
    }

    engine.GetManager()->DestroyAllEntities();
    engine.RegisterComponents();
    engine.SpawnEntities(reloadSnapshot);

    reloadSnapshot.clear();
    reloadSnapshotPending = false;
    engine.SetSaveBlocked("");
    recompiling = false;
    return true;
}

void EditorApp::ProcessHotReloading()
{
    ProjectModuleLoader *loader = Engine::get().GetProjectModuleLoader();
    if (!loader)
        return;

    if (loader->ConsumeReloadRequest())
        recompileRequested = true;

    // Only reload while editing (never mid-play) and not mid-load.
    if (!recompileRequested || playState != PlayState::Edit || Engine::get().IsLoading())
        return;

    recompileRequested = false;
    ReloadProjectScripts();
}
