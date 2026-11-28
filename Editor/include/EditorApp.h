#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include <SFML/Graphics.hpp>

#include "Events.h"
#include "SerializedComponent.h"
#include "SerializedEntity.h"

class Entity;

// The editor application: owns everything the exported game does not need,
// and drives the shared Engine (the world) through its public API.
//
//   - window + ImGui setup, editor update/render loop, editor shutdown
//   - Play / Pause / Stop, and restoring the edit-mode scene on Stop
//   - selection and entity dragging, the editor camera
//   - script hot reload (with an in-memory scene snapshot)
//
// main.cpp: EditorApp::get().Init(); while (IsRunning()) { Events(); Update(); Render(); } Shutdown();
class EditorApp
{
public:
    enum class PlayState
    {
        Edit,    // editing; editor tools active
        Playing, // simulating
        Paused   // play session paused; editor tools active
    };

    static EditorApp &get();

    // ---- Lifetime / frame --------------------------------------------------------
    void Init();
    bool IsRunning() const;
    void Events();
    void Update();
    void Render();
    void Shutdown();

    // ---- Play mode ------------------------------------------------------------------
    PlayState GetPlayState() const { return playState; }
    void Play();  // from Edit: snapshot the scene, Awake everything. From Paused: resume.
    void Pause();
    void Stop();  // back to the edit-mode scene as it was when Play was pressed

    // ---- Selection / dragging ----------------------------------------------------------
    // Name of the entity being dragged in the scene view ("" = none).
    bool DraggingEntity() const { return !draggedEntity.empty(); }
    const std::string &GetDraggedEntity() const { return draggedEntity; }
    void TriggerDragging(const std::string &entityName);
    void ClearInspector();

    // ---- Camera -----------------------------------------------------------------------
    // Smoothly centres the editor camera on the entity.
    void FocusOnEntity(Entity *entity);

    // ---- Project & hot reload ------------------------------------------------------------
    bool OpenProject(const std::string &projectPath);
    void RequestScriptRecompile() { recompileRequested = true; }
    bool IsRecompiling() const { return recompiling; }
    bool ReloadProjectScripts();

private:
    // <project>/Generated/last_scene.txt: the scene to reopen with the project.
    std::filesystem::path LastSceneFile() const;

    EditorApp() = default;

    void OpenProject(const OpenProjectEvent &event) { OpenProject(event.projectPath); }
    void ProcessHotReloading();
    void UpdateEditorCamera(float dt);
    void RestoreEditScene();

    bool imguiInitialized = false;

    // Play mode
    PlayState playState = PlayState::Edit;
    bool awakened = false; // the scene has been Awake'd since the last Stop
    std::vector<SerializedEntity> playSnapshot;
    bool hasPlaySnapshot = false;
    std::string playSelectedGUID;

    // Hot reload
    bool recompileRequested = false;
    bool recompiling = false;
    std::vector<SerializedEntity> reloadSnapshot;
    bool reloadSnapshotPending = false;

    // Selection / dragging
    std::string draggedEntity;

    // Camera
    bool cameraDragging = false;
    sf::Vector2f cameraDragStart;
    std::string focusTargetGUID;
    float focusSpeed = 5.f;
};
