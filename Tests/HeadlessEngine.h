#pragma once

#include <cmath>
#include <filesystem>
#include <string>

#include "Engine.h"
#include "SceneManager.h"
#include "Logger.h"
#include "Platform.h"

// The real engine with a hidden window (it still needs a display; CI runs the
// tests under xvfb) and a throwaway project folder in the temp directory, so
// scenes and prefabs can be saved and loaded without touching real projects.
// One per process: Engine is a singleton and can't be started twice.
//
// Run from the engine root (ctest does): the engine loads its font from
// Assets/ there.
class HeadlessEngine
{
public:
    explicit HeadlessEngine(const std::string &testName)
    {
        project = std::filesystem::temp_directory_path() /
                  ("kitsomo_it_" + testName + "_" + std::to_string(Platform::ProcessId()));
        std::filesystem::remove_all(project);
        std::filesystem::create_directories(project / "Assets" / "Scenes");
        std::filesystem::create_directories(project / "Assets" / "Prefabs");

        SceneManager::get().SetProjectRoot(project.string());
        Engine::get().InitHeadless();
    }

    ~HeadlessEngine()
    {
        Engine::get().Shutdown();
        SceneManager::get().ClearProjectRoot();
        std::error_code ignored;
        std::filesystem::remove_all(project, ignored);
    }

    HeadlessEngine(const HeadlessEngine &) = delete;
    HeadlessEngine &operator=(const HeadlessEngine &) = delete;

    Engine &engine() { return Engine::get(); }
    EntityManager &manager() { return *Engine::get().GetManager(); }

    // Spawn and make the entity live (what the next frame would do).
    Entity *Spawn(Entity *entity)
    {
        Engine::get().Spawn(entity);
        manager().ValidateAdded();
        entity->ValidateAddedComponents();
        return entity;
    }

    // Runs `seconds` of gameplay in frames of `frameDt`.
    void Run(float seconds, float frameDt = 1.f / 60.f)
    {
        const int frames = static_cast<int>(std::lround(seconds / frameDt));
        for (int i = 0; i < frames; ++i)
            Engine::get().StepGameplay(frameDt);
    }

    Entity *Find(const std::string &name)
    {
        for (auto &e : manager().GetEntities())
            if (e && e->GetName() == name)
                return e.get();
        return nullptr;
    }

    const std::filesystem::path &ProjectRoot() const { return project; }

private:
    std::filesystem::path project;
};
