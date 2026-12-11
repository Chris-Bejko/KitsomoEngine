// ECSEngineProjectCheck: headless verification of a real project.
//
//   ECSEngineProjectCheck <projectRoot>      (run from the engine root)
//
// Opens the project through the normal editor path (builds and loads the
// scripts DLL), then for every scene and prefab:
//
//   1. Load      - no errors, no unknown components, no rejected field values.
//   2. Counts    - loaded entities/components match the file.
//   3. Fidelity  - every field value in the file survives load -> save,
//                  comparing old string values to the new typed ones
//                  ("5.000000" == 5, "x|y" == [x, y], "e|c" == {entity, component}).
//   4. Stability - save -> reload -> save produces identical JSON.
//
// The project's own files are never written: round-trip saves go to
// <project>/Generated/ProjectCheck/. Exit code 0 = all passed.

#include <algorithm>
#include <cctype>
#include <functional>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

#include "ComponentRefField.h"
#include "ComponentRegistry.h"
#include "EntityRefField.h"
#include "MoveEntityCommand.h"
#include "ScaleEntityCommand.h"
#include "UIRect.h"
#include "AssetReference.h"
#include "Handle.h"
#include "SerializableScript.h"
#include "Transform.h"
#include "ComponentVectorField.h"
#include "EntityVectorField.h"
#include "EditorApp.h"
#include "Engine.h"
#include "Entity.h"
#include "FieldJson.h"
#include "Logger.h"
#include "ProjectExporter.h"
#include "ReferenceLookup.h"
#include "SceneFormat.h"
#include "SceneManager.h"
#include "UIButton.h"
#include "nlohmann/json.hpp"

#include "Platform.h"

// Last, so its macros can't clash with names in the engine headers above.
#ifdef _WIN32
#include <Windows.h>
#else
#include <chrono>
#include <csignal>
#include <spawn.h>
#include <sys/wait.h>
#include <thread>

extern char **environ;
#endif

namespace fs = std::filesystem;
using json = nlohmann::json;

namespace
{
    // Runs the exported game with `--frames N --hidden` and returns its exit
    // code (-1 if it could not be started or did not finish within a minute).
    int RunExportedGame(const fs::path &exe, int frames)
    {
#ifndef _WIN32
        const std::string exePath = exe.string();
        const std::string frameCount = std::to_string(frames);
        char *argv[] = {const_cast<char *>(exePath.c_str()), const_cast<char *>("--frames"),
                        const_cast<char *>(frameCount.c_str()), const_cast<char *>("--hidden"), nullptr};
        pid_t pid = 0;
        if (posix_spawn(&pid, exePath.c_str(), nullptr, nullptr, argv, environ) != 0)
            return -1;

        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(60);
        int status = 0;
        while (waitpid(pid, &status, WNOHANG) == 0)
        {
            if (std::chrono::steady_clock::now() > deadline)
            {
                kill(pid, SIGKILL);
                waitpid(pid, &status, 0);
                return -1;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(50));
        }
        return WIFEXITED(status) ? WEXITSTATUS(status) : -1;
#else
        std::wstring commandLine = L"\"" + exe.wstring() + L"\" --frames " + std::to_wstring(frames) + L" --hidden";
        STARTUPINFOW startup{};
        startup.cb = sizeof(startup);
        PROCESS_INFORMATION process{};
        if (!CreateProcessW(exe.wstring().c_str(), commandLine.data(), nullptr, nullptr, FALSE, 0, nullptr,
                            nullptr, &startup, &process))
            return -1;

        int result = -1;
        if (WaitForSingleObject(process.hProcess, 60000) == WAIT_OBJECT_0)
        {
            DWORD code = 0;
            GetExitCodeProcess(process.hProcess, &code);
            result = static_cast<int>(code);
        }
        else
        {
            TerminateProcess(process.hProcess, 1);
        }
        CloseHandle(process.hThread);
        CloseHandle(process.hProcess);
        return result;
#endif
    }

    // ---- log capture ---------------------------------------------------------

    struct LogCapture
    {
        std::vector<std::string> errors;
        std::vector<std::string> warnings;

        void Clear()
        {
            errors.clear();
            warnings.clear();
        }
    };

    LogCapture g_log;

    // ---- report --------------------------------------------------------------

    struct FileResult
    {
        std::string label;
        std::vector<std::string> failures;
        std::vector<std::string> notes;
    };

    // ---- file helpers --------------------------------------------------------

    bool ReadJson(const fs::path &path, json &out, std::string &error)
    {
        std::ifstream file(path);
        if (!file)
        {
            error = "cannot open";
            return false;
        }
        try
        {
            file >> out;
        }
        catch (const json::exception &e)
        {
            error = e.what();
            return false;
        }
        if (!SceneFormat::Migrate(out, error))
            return false;
        return true;
    }

    bool IsRegistered(const std::string &type)
    {
        return ComponentRegistry::get().GetAll().count(type) != 0;
    }

    // ---- semantic value comparison (legacy string vs typed) -------------------

    bool NearlyEqual(double a, double b)
    {
        return std::fabs(a - b) <= 1e-4 * std::max(1.0, std::max(std::fabs(a), std::fabs(b)));
    }

    std::vector<std::string> Split(const std::string &s, char sep)
    {
        std::vector<std::string> parts;
        std::stringstream ss(s);
        std::string token;
        while (std::getline(ss, token, sep))
            parts.push_back(token);
        return parts;
    }

    bool IsEmptyValue(const json &v)
    {
        return v.is_null() || (v.is_string() && (v.get<std::string>().empty() || v.get<std::string>() == "null")) ||
               (v.is_array() && v.empty());
    }

    // True if `saved` (typed, v2) represents the same value as `original`
    // (typed, or a v1 string).
    // "C:\..." or "C:/...": absolute on Windows, and still recognised on other
    // platforms, where fs::path calls it relative.
    bool IsWindowsAbsolutePath(const std::string &s)
    {
        return s.size() > 2 && std::isalpha(static_cast<unsigned char>(s[0])) && s[1] == ':' && (s[2] == '\\' || s[2] == '/');
    }

    bool SameValue(const json &original, const json &saved)
    {
        if (original == saved)
            return true;
        if (IsEmptyValue(original) && IsEmptyValue(saved))
            return true;

        if (original.is_number() && saved.is_number())
            return NearlyEqual(original.get<double>(), saved.get<double>());

        if (original.is_string())
        {
            const std::string text = original.get<std::string>();

            // An absolute asset path in an older file is saved project-relative
            // (the migration NoteAbsolutePathsInFile reports).
            if (saved.is_string() && (fs::path(text).is_absolute() || IsWindowsAbsolutePath(text)) &&
                AssetReference::ToStoredPath(text) == saved.get<std::string>())
                return true;

            if (saved.is_number())
            {
                float parsed = 0.f;
                return FieldJson::ReadFloat(original, parsed) && NearlyEqual(parsed, saved.get<double>());
            }
            if (saved.is_boolean())
            {
                bool parsed = false;
                return FieldJson::ReadBool(original, parsed) && parsed == saved.get<bool>();
            }
            if (saved.is_object())
            {
                std::string e, c;
                return ReferenceLookup::ParseComponentRef(original, e, c) && saved.value("entity", "") == e &&
                       saved.value("component", "") == c;
            }
            if (saved.is_array())
            {
                // "a;b;c" lists, or "x|y" vectors.
                const char sep = (text.find(';') != std::string::npos || saved.empty() || saved[0].is_array() ||
                                  saved[0].is_object() || saved[0].is_string() || saved[0].is_null())
                                     ? ';'
                                     : '|';
                std::vector<std::string> parts = Split(text, sep);
                if (sep == ';')
                {
                    // v1 lists skipped empty tokens on load.
                    std::vector<std::string> nonEmpty;
                    for (auto &p : parts)
                        if (!p.empty() && p != "null")
                            nonEmpty.push_back(p);
                    parts = nonEmpty;
                }
                if (parts.size() != saved.size())
                    return false;
                for (size_t i = 0; i < parts.size(); ++i)
                    if (!SameValue(json(parts[i]), saved[i]))
                        return false;
                return true;
            }
        }

        if (original.is_boolean() && saved.is_boolean())
            return original.get<bool>() == saved.get<bool>();

        return false;
    }

    // ---- scene comparison ------------------------------------------------------

    // Components of one entity in a migrated file, registered types only.
    std::vector<const json *> RegisteredComponents(const json &entity)
    {
        std::vector<const json *> result;
        if (!entity.contains("components") || !entity["components"].is_array())
            return result;
        for (const json &c : entity["components"])
            if (c.contains("type") && c["type"].is_string() && IsRegistered(c["type"].get<std::string>()))
                result.push_back(&c);
        return result;
    }

    // Compares entity-by-entity (pairs given by the caller), component-by-component
    // in order, and field-by-field.
    void CompareEntities(const json &originalEntity, const json &savedEntity, const std::string &where, FileResult &result)
    {
        const auto originalComponents = RegisteredComponents(originalEntity);
        const auto savedComponents = RegisteredComponents(savedEntity);

        if (originalComponents.size() != savedComponents.size())
        {
            result.failures.push_back(where + ": " + std::to_string(originalComponents.size()) + " components in file, " +
                                      std::to_string(savedComponents.size()) + " after load");
            return;
        }

        // Pair components by type and occurrence (the 2nd BoxCollider in the
        // file with the 2nd BoxCollider saved). Order only affects update
        // order, and Transform is always first once loaded, so a different
        // order is a note; the save->reload->save check still catches churn.
        std::map<std::string, std::vector<const json *>> savedByType;
        for (const json *c : savedComponents)
            savedByType[(*c)["type"].get<std::string>()].push_back(c);
        std::map<std::string, size_t> seen;

        for (size_t i = 0; i < originalComponents.size(); ++i)
        {
            if ((*originalComponents[i])["type"] != (*savedComponents[i])["type"])
            {
                result.notes.push_back(where + ": component order differs from the file (normalised on save)");
                break;
            }
        }

        for (size_t i = 0; i < originalComponents.size(); ++i)
        {
            const json &o = *originalComponents[i];
            const std::string type = o["type"].get<std::string>();
            const std::string at = where + " / " + type;

            auto &candidates = savedByType[type];
            const size_t index = seen[type]++;
            if (index >= candidates.size())
            {
                result.failures.push_back(at + ": missing after load");
                continue;
            }
            const json &s = *candidates[index];

            const json originalFields = o.contains("fields") && o["fields"].is_object() ? o["fields"] : json::object();
            const json savedFields = s.contains("fields") && s["fields"].is_object() ? s["fields"] : json::object();

            for (const auto &[name, value] : originalFields.items())
            {
                auto it = savedFields.find(name);
                if (it == savedFields.end())
                {
                    result.notes.push_back(at + "." + name + ": in the file but no longer a field in code (dropped on save)");
                    continue;
                }
                if (!SameValue(value, *it))
                    result.failures.push_back(at + "." + name + ": file " + value.dump() + " -> saved " + it->dump());
            }
        }
    }

    // ---- engine helpers --------------------------------------------------------

    void ClearScene()
    {
        Engine::get().GetManager()->DestroyAllEntities();
        Engine::get().ProcessDestroyQueue();
    }

    size_t LiveEntityCount()
    {
        auto *manager = Engine::get().GetManager();
        manager->ValidateAdded();
        return manager->GetEntities().size();
    }

    // ---- engine self-test: reference fields -----------------------------------
    //
    // Raw pointers, Handle<T> and lists of both, against real entities: save,
    // load (into a fresh script), destroy a target, and the inspector's list
    // editing. Independent of the project's content.

    struct ReferenceTestScript : public SerializableScript
    {
        Handle<Entity> one;
        Handle<Transform> oneTransform;
        std::vector<Handle<Entity>> entities;
        std::vector<Handle<Transform>> transforms;
        std::vector<Entity *> rawEntities;
        std::vector<Transform *> rawTransforms;

        bool Init() override
        {
            Field("one", one);
            Field("oneTransform", oneTransform);
            Field("entities", entities);
            Field("transforms", transforms);
            Field("rawEntities", rawEntities);
            Field("rawTransforms", rawTransforms);
            return true;
        }

        json Save() const
        {
            json out = json::object();
            for (const auto &field : GetSerializedFields())
                out[field->GetName()] = field->Serialize();
            return out;
        }

        bool Load(const json &in, std::string &error)
        {
            for (const auto &field : GetSerializedFields())
                if (!field->Deserialize(in.at(field->GetName())))
                {
                    error = std::string("Deserialize failed: ") + field->GetName();
                    return false;
                }
            ResolvePointers();
            return true;
        }

        SerializedField *Find(const std::string &name) const
        {
            for (const auto &field : GetSerializedFields())
                if (field->GetName() == name)
                    return field.get();
            return nullptr;
        }
    };

    FileResult CheckReferenceFields()
    {
        FileResult result;
        result.label = "engine reference fields (Handle<T>, lists)";
        auto fail = [&](const std::string &what) { result.failures.push_back(what); };

        ClearScene();
        Engine &engine = Engine::get();
        Entity *a = new Entity("ref-test-a");
        Entity *b = new Entity("ref-test-b");
        Entity *c = new Entity("ref-test-c");
        engine.Spawn(a);
        engine.Spawn(b);
        engine.Spawn(c);
        engine.GetManager()->ValidateAdded();
        const std::string guidB = b->GetGUID();

        ReferenceTestScript source;
        source.Init();
        source.one = b;
        source.oneTransform = b->transform;
        source.entities = {a, b, c};
        source.transforms = {a->transform, b->transform, c->transform};
        source.rawEntities = {a, b, c};
        source.rawTransforms = {a->transform, c->transform};

        const json saved = source.Save();
        if (saved["entities"] != saved["rawEntities"])
            fail("a Handle<Entity> list saves differently from an Entity* list: " + saved["entities"].dump());
        if (saved["entities"].size() != 3 || saved["transforms"].size() != 3)
            fail("saved lists have the wrong length: " + saved.dump());

        // Load into a fresh script.
        ReferenceTestScript loaded;
        loaded.Init();
        std::string error;
        if (!loaded.Load(saved, error))
            fail(error);
        if (loaded.one.Get() != b || loaded.oneTransform.Get() != b->transform)
            fail("single handles did not resolve after load");
        if (loaded.entities.size() != 3 || loaded.entities[0].Get() != a || loaded.entities[1].Get() != b ||
            loaded.entities[2].Get() != c)
            fail("Handle<Entity> list did not resolve after load");
        if (loaded.transforms.size() != 3 || loaded.transforms[2].Get() != c->transform)
            fail("Handle<Transform> list did not resolve after load");
        if (loaded.rawTransforms.size() != 2 || loaded.rawTransforms[1] != c->transform)
            fail("Transform* list did not resolve after load");
        if (loaded.Save() != saved)
            fail("save -> load -> save changed the data: " + loaded.Save().dump());

        // Destroy b: handles to it (single and in lists) read as empty, the
        // lists keep their length, and a save still remembers b's GUID.
        engine.QueueDestroy(guidB);
        engine.ProcessDestroyQueue();
        b = nullptr;
        // The raw-pointer lists now hold b's freed address; reading it would
        // be undefined behaviour (which is what handles are for), so drop them.
        loaded.rawEntities.clear();
        loaded.rawTransforms.clear();
        if (loaded.one || !loaded.one.IsDestroyed() || loaded.oneTransform)
            fail("handles to a destroyed entity/component are not empty");
        if (loaded.entities.size() != 3 || loaded.entities[1].Get() != nullptr || loaded.entities[0].Get() != a)
            fail("Handle<Entity> list entry for a destroyed entity is not empty (or the list changed length)");
        if (loaded.transforms[1].Get() != nullptr || loaded.transforms[0].Get() != a->transform)
            fail("Handle<Transform> list entry for a destroyed component is not empty");
        const json afterDestroy = loaded.Save();
        if (afterDestroy["entities"][1] != guidB)
            fail("saving after the target was destroyed lost its GUID: " + afterDestroy["entities"].dump());

        // Loading a list whose entity no longer exists drops that entry.
        ReferenceTestScript reloaded;
        reloaded.Init();
        if (!reloaded.Load(afterDestroy, error))
            fail(error);
        if (reloaded.entities.size() != 2 || reloaded.entities[0].Get() != a || reloaded.entities[1].Get() != c)
            fail("loading a list with a missing entity did not drop it");

        // Inspector editing on handle lists.
        auto *entityList = dynamic_cast<EntityVectorField *>(reloaded.Find("entities"));
        auto *componentList = dynamic_cast<ComponentListField *>(reloaded.Find("transforms"));
        if (!entityList || !componentList)
        {
            fail("handle lists are not drawn as list<entity> / list<component>");
        }
        else
        {
            entityList->Add();
            entityList->Set(2, a);
            if (reloaded.entities.size() != 3 || reloaded.entities[2].Get() != a || entityList->Get(2) != a)
                fail("list<entity> Add/Set did not reach the Handle list");
            entityList->Remove(0);
            if (reloaded.entities.size() != 2 || reloaded.entities[0].Get() != c)
                fail("list<entity> Remove did not reach the Handle list");

            componentList->Add();
            if (!componentList->Set(componentList->Size() - 1, c->transform) ||
                reloaded.transforms.back().Get() != c->transform)
                fail("list<component> Add/Set did not reach the Handle list");
            entityList->Refresh();
            componentList->Refresh();
        }

        ClearScene();
        return result;
    }

    // ---- engine self-test: move/scale commands (gizmo + undo) ---------------
    //
    // UI elements are moved/resized through their UIRect (anchor offset, size),
    // everything else through its Transform. Execute and Undo must both land
    // there and leave the other untouched.
    FileResult CheckEditorCommands()
    {
        FileResult result;
        result.label = "engine move/scale commands (UI and world)";
        auto fail = [&](const std::string &what) { result.failures.push_back(what); };

        ClearScene();
        Engine &engine = Engine::get();

        Entity *world = new Entity("command-test-world");
        engine.Spawn(world);
        engine.GetManager()->ValidateAdded();
        world->transform->position = Vector2F(1, 2);
        world->transform->scale = Vector2F(1, 1);

        MoveEntityCommand move(world, Vector2F(1, 2), Vector2F(10, 20));
        ScaleEntityCommand scale(world, Vector2F(1, 1), Vector2F(2, 3));
        move.Execute();
        scale.Execute();
        if (world->transform->position != Vector2F(10, 20) || world->transform->scale != Vector2F(2, 3))
            fail("world entity: Execute did not move/scale the Transform");
        move.Undo();
        scale.Undo();
        if (world->transform->position != Vector2F(1, 2) || world->transform->scale != Vector2F(1, 1))
            fail("world entity: Undo did not restore the Transform");

        // A UI element: use the project's UIButton prefab if it has one.
        const fs::path uiPrefab = SceneManager::get().GetPrefabDirectory() / "UIButton.prefab";
        Entity *ui = fs::exists(uiPrefab) ? engine.SpawnPrefab(uiPrefab.string(), Vector2F(0, 0)) : nullptr;
        if (ui && ui->HasComponent<UIRect>())
        {
            engine.GetManager()->ValidateAdded();
            UIRect &rect = ui->GetComponent<UIRect>();
            const Vector2F offset = rect.anchorOffset, size = rect.sizeDelta, transformScale = ui->transform->scale;

            MoveEntityCommand uiMove(ui, offset, offset + Vector2F(5, 6));
            ScaleEntityCommand uiScale(ui, size, Vector2F(321, 123));
            uiMove.Execute();
            uiScale.Execute();
            if (rect.anchorOffset != offset + Vector2F(5, 6) || rect.sizeDelta != Vector2F(321, 123))
                fail("UI element: Execute did not move/resize the UIRect");
            if (ui->transform->scale != transformScale)
                fail("UI element: resizing changed Transform.scale (the rect size leaked into it)");
            uiMove.Undo();
            uiScale.Undo();
            if (rect.anchorOffset != offset || rect.sizeDelta != size)
                fail("UI element: Undo did not restore the UIRect");
        }
        else
        {
            result.notes.push_back("no UIButton prefab with a UIRect; UI part skipped");
        }

        ClearScene();
        return result;
    }

    void CollectLog(FileResult &result, const std::string &phase)
    {
        for (const auto &e : g_log.errors)
            result.failures.push_back(phase + " error: " + e);
        for (const auto &w : g_log.warnings)
        {
            // Unknown components and rejected values are real problems.
            const bool serious = w.find("Unknown component") != std::string::npos || w.find("Field '") != std::string::npos;
            (serious ? result.failures : result.notes).push_back(phase + " warning: " + w);
        }
        g_log.Clear();
    }

    // Save the current scene to `path`, return the parsed result.
    bool SaveAndRead(const fs::path &path, json &out, FileResult &result)
    {
        fs::create_directories(path.parent_path());
        Engine::get().Save(path.string());
        std::string error;
        if (!ReadJson(path, out, error))
        {
            result.failures.push_back("could not read back " + path.filename().string() + ": " + error);
            return false;
        }
        return true;
    }

    // save -> reload -> save must be identical.
    void CheckStable(const json &firstSave, const fs::path &firstPath, const fs::path &secondPath, FileResult &result)
    {
        ClearScene();
        g_log.Clear();
        if (!Engine::get().Load(firstPath.string()))
            result.failures.push_back("re-loading the saved copy failed");
        CollectLog(result, "reload");

        json secondSave;
        if (!SaveAndRead(secondPath, secondSave, result))
            return;
        if (secondSave != firstSave)
            result.failures.push_back("save -> reload -> save is not stable (" + firstPath.filename().string() + " vs " +
                                      secondPath.filename().string() + ")");
    }

    // Every saved entity/component reference must point at something that
    // exists once the scene is loaded (what Play's Awake relies on).
    void CheckReferences(FileResult &result)
    {
        for (auto &entity : Engine::get().GetManager()->GetEntities())
        {
            for (auto &component : entity->GetComponents())
            {
                for (auto &field : component->GetSerializedFields())
                {
                    const std::string kind = field->GetTypeName();
                    const json stored = field->Serialize(); // before Resolve() can clear it
                    field->Resolve();

                    const std::string where = "'" + entity->GetName() + "' / " + ComponentTypeName(typeid(*component)) + "." +
                                              field->GetName();

                    if (kind == "component_ref")
                    {
                        auto *ref = static_cast<ComponentRefField *>(field.get());
                        if (!stored.is_null() && !ref->Get())
                            result.failures.push_back(where + ": component reference " + stored.dump() + " does not resolve");
                    }
                    else if (kind == "entity_ref")
                    {
                        auto *ref = static_cast<EntityRefField *>(field.get());
                        if (!stored.is_null() && !ref->Get())
                            result.failures.push_back(where + ": entity reference " + stored.dump() + " does not resolve");
                    }
                }
            }
        }
    }

    // Every asset reference (texture, sound, prefab) must be stored relative
    // to the project (so exported games and other PCs find it) and exist.
    void CheckAssets(FileResult &result)
    {
        for (auto &entity : Engine::get().GetManager()->GetEntities())
        {
            for (auto &component : entity->GetComponents())
            {
                for (auto &field : component->GetSerializedFields())
                {
                    if (std::string(field->GetTypeName()) != "asset")
                        continue;
                    const json stored = field->Serialize();
                    if (!stored.is_string() || stored.get<std::string>().empty())
                        continue;
                    const std::string path = stored.get<std::string>();
                    const std::string where = "'" + entity->GetName() + "' / " + ComponentTypeName(typeid(*component)) + "." +
                                              field->GetName();
                    if (fs::path(path).is_absolute())
                        result.failures.push_back(where + ": asset path is absolute (" + path +
                                                  "); an exported game or another PC won't find it");
                    else if (!fs::exists(SceneManager::get().ResolveProjectPath(path)))
                        result.failures.push_back(where + ": asset file missing: " + path);
                }
            }
        }
    }

    // Absolute paths written in the file itself (older saves). They load fine
    // (they are made relative on load); saving the file stores them relative.
    void NoteAbsolutePathsInFile(const json &value, FileResult &result)
    {
        size_t count = 0;
        std::function<void(const json &)> walk = [&](const json &v) {
            if (v.is_string())
            {
                if (IsWindowsAbsolutePath(v.get<std::string>()))
                    ++count;
            }
            else if (v.is_structured())
            {
                for (const auto &child : v)
                    walk(child);
            }
        };
        walk(value);
        if (count > 0)
            result.notes.push_back(std::to_string(count) + " absolute path(s) in the file (loaded as project-relative; re-save to store them relative)");
    }

    // Inspect the CURRENT pointers of reference fields (no re-resolving):
    // a pointer must be null or point at a live entity/component.
    void CheckLivePointers(FileResult &result, const std::string &phase)
    {
        for (auto &entity : Engine::get().GetManager()->GetEntities())
        {
            for (auto &component : entity->GetComponents())
            {
                for (auto &field : component->GetSerializedFields())
                {
                    const std::string kind = field->GetTypeName();
                    const std::string where = phase + ": '" + entity->GetName() + "' / " + ComponentTypeName(typeid(*component)) + "." + field->GetName();
                    if (kind == "component_ref")
                    {
                        auto *ref = static_cast<ComponentRefField *>(field.get());
                        if (ref->Get() && !ReferenceLookup::IsLive(ref->Get()))
                            result.failures.push_back(where + ": DANGLING component pointer");
                        else if (!ref->Get() && ref->IsMissing())
                        {
                            const json stored = ref->Serialize();
                            std::string detail = " stored=" + stored.dump();
                            if (Entity *target = ReferenceLookup::FindEntity(stored.value("entity", "")))
                            {
                                detail += " entity found ('" + target->GetName() + "'), its components:";
                                for (auto &c : target->GetComponents())
                                    detail += " " + ComponentTypeName(typeid(*c)) + "=" + c->GetGUID().substr(0, 8);
                            }
                            else
                                detail += " entity NOT found";
                            Component *found = ReferenceLookup::FindComponent(stored.value("entity", ""), stored.value("component", ""));
                            detail += found ? (" | FindComponent -> " + ComponentTypeName(typeid(*found))) : " | FindComponent -> null";
                            ref->Resolve();
                            detail += ref->Get() ? " | Resolve() fixed it" : " | Resolve() still null (setter rejected it)";
                            result.failures.push_back(where + ": unresolved component reference" + detail);
                        }
                    }
                    else if (kind == "entity_ref")
                    {
                        auto *ref = static_cast<EntityRefField *>(field.get());
                        if (ref->Get() && !ReferenceLookup::IsLive(ref->Get()))
                            result.failures.push_back(where + ": DANGLING entity pointer");
                        else if (!ref->Get() && ref->IsMissing())
                            result.failures.push_back(where + ": unresolved entity reference");
                    }
                }
            }
        }
    }

    // ---- per-file checks -------------------------------------------------------

    FileResult CheckScene(const std::string &sceneName, const fs::path &outDir)
    {
        FileResult result;
        result.label = "scene  " + sceneName;

        const fs::path file = SceneManager::get().GetSceneDirectory() / (sceneName + ".scene");
        json original;
        std::string error;
        if (!ReadJson(file, original, error))
        {
            result.failures.push_back("cannot parse: " + error);
            return result;
        }

        ClearScene();
        g_log.Clear();
        SceneManager::get().LoadScene(sceneName, SceneLoadMode::Replace);
        CollectLog(result, "load");

        const size_t expected = original["entities"].size();
        const size_t loaded = LiveEntityCount();
        if (loaded != expected)
            result.failures.push_back(std::to_string(expected) + " entities in file, " + std::to_string(loaded) + " loaded");

        CheckReferences(result);
        CheckAssets(result);
        NoteAbsolutePathsInFile(original, result);

        json firstSave;
        const fs::path firstPath = outDir / (sceneName + ".1.scene");
        if (!SaveAndRead(firstPath, firstSave, result))
            return result;

        // Pair entities by GUID (scenes keep their GUIDs).
        std::map<std::string, const json *> savedByGuid;
        for (const json &e : firstSave["entities"])
            savedByGuid[e.value("guid", "")] = &e;

        for (const json &e : original["entities"])
        {
            const std::string guid = e.value("guid", "");
            const std::string where = "'" + e.value("name", "?") + "'";
            auto it = savedByGuid.find(guid);
            if (it == savedByGuid.end())
            {
                result.failures.push_back(where + ": entity missing after load");
                continue;
            }
            if (it->second->value("parent", "") != e.value("parent", ""))
                result.failures.push_back(where + ": parent changed");
            CompareEntities(e, *it->second, where, result);
        }

        // Play for a couple of seconds, Stop, and check Stop restored the scene.
        std::cout << "[check] playing scene '" << sceneName << "'..." << std::endl;
        Engine &engine = Engine::get();
        g_log.Clear();
        // Two Play/Stop cycles: the second plays the scene Stop rebuilt.
        for (int cycle = 1; cycle <= 2; ++cycle)
        {
            std::cout << "[check]   play cycle " << cycle << std::endl;
            EditorApp::get().Play(); // snapshot + Awake
            CheckLivePointers(result, "play cycle " + std::to_string(cycle) + " after Awake");
            std::cout << "[check]     pointers checked (" << result.failures.size() << " failures so far)" << std::endl;
            for (const auto &f : result.failures) std::cout << "[check]       " << f << std::endl;
            auto *manager = engine.GetManager();
            const float dt = 1.f / 60.f;
            auto runFrames = [&](int count) {
                for (int frame = 0; frame < count; ++frame)
                {
                    manager->fixedUpdate(dt);
                    manager->Collisions();
                    manager->update(dt);
                    engine.ProcessDestroyQueue();
                }
            };
            runFrames(120);

            // Click every in-game UI button in turn (menus often activate the
            // actual gameplay entities), playing a second after each click.
            std::vector<std::string> buttons;
            for (auto &e : manager->GetEntities())
                if (e->HasComponent<UIButton>())
                    buttons.push_back(e->GetGUID());
            for (const std::string &guid : buttons)
            {
                Entity *e = ReferenceLookup::FindEntity(guid);
                if (!e || !e->HasComponent<UIButton>())
                    continue;
                std::cout << "[check]     click '" << e->GetName() << "'" << std::endl;
                e->GetComponent<UIButton>().FireOnClick();
                runFrames(60);
            }

            EditorApp::get().Stop(); // restore the snapshot
        }
        CollectLog(result, "play");
        std::cout << "[check] stopped." << std::endl;

        json afterStop;
        if (SaveAndRead(outDir / (sceneName + ".afterStop.scene"), afterStop, result) && afterStop != firstSave)
            result.failures.push_back("Play -> Stop did not restore the scene exactly");

        CheckStable(firstSave, firstPath, outDir / (sceneName + ".2.scene"), result);
        return result;
    }

    size_t CountHierarchy(Entity *root)
    {
        size_t count = 1;
        for (Entity *child : root->GetChildren())
            if (child)
                count += CountHierarchy(child);
        return count;
    }

    FileResult CheckPrefab(const fs::path &file, const fs::path &outDir)
    {
        FileResult result;
        result.label = "prefab " + file.filename().string();

        json original;
        std::string error;
        if (!ReadJson(file, original, error))
        {
            result.failures.push_back("cannot parse: " + error);
            return result;
        }

        ClearScene();
        g_log.Clear();
        Entity *root = Engine::get().SpawnPrefab(file.string(), Vector2F(0, 0));
        CollectLog(result, "spawn");

        if (!root)
        {
            result.failures.push_back("SpawnPrefab returned nothing");
            return result;
        }
        CheckAssets(result);
        NoteAbsolutePathsInFile(original, result);

        const size_t expected = original["entities"].size();
        const size_t spawned = CountHierarchy(root);
        if (spawned != expected)
            result.failures.push_back(std::to_string(expected) + " entities in prefab, " + std::to_string(spawned) + " spawned");

        json firstSave;
        const std::string stem = file.stem().string();
        const fs::path firstPath = outDir / ("prefab_" + stem + ".1.scene");
        if (!SaveAndRead(firstPath, firstSave, result))
            return result;

        // Prefab instances get fresh GUIDs, so pair the root by the GUID we got
        // back and compare it with the file's first (root) entity.
        const json *savedRoot = nullptr;
        for (const json &e : firstSave["entities"])
            if (e.value("guid", "") == root->GetGUID())
                savedRoot = &e;

        if (!savedRoot)
            result.failures.push_back("spawned root not found in saved scene");
        else if (!original["entities"].empty())
        {
            // Root position is overwritten by SpawnPrefab; compare everything else.
            json fileRoot = original["entities"][0];
            json rootCopy = *savedRoot;
            for (json *e : {&fileRoot, &rootCopy})
                for (json &c : (*e)["components"])
                    if (c.value("type", "") == "Transform" && c.contains("fields"))
                    {
                        c["fields"].erase("position.x");
                        c["fields"].erase("position.y");
                    }
            CompareEntities(fileRoot, rootCopy, "root '" + root->GetName() + "'", result);
        }

        CheckStable(firstSave, firstPath, outDir / ("prefab_" + stem + ".2.scene"), result);
        return result;
    }
}

int main(int argc, char *argv[])
{
    // Options (after <projectRoot>, any order):
    //   --export <dir>  also run the real exporter (build, copy, generate,
    //                   configure, build) into <dir>, then run the game.
    //                   Release by default (what users ship);
    //   --debug         ... export a Debug build instead.
    std::string exportDir;
    std::string exportConfiguration = "Release";
    bool badArguments = argc < 2;
    for (int i = 2; i < argc; ++i)
    {
        const std::string arg = argv[i];
        if (arg == "--export" && i + 1 < argc)
            exportDir = argv[++i];
        else if (arg == "--debug")
            exportConfiguration = "Debug";
        else
            badArguments = true;
    }
    if (badArguments || (exportConfiguration == "Debug" && exportDir.empty()))
    {
        std::cerr << "usage: ECSEngineProjectCheck <projectRoot> [--export <dir> [--debug]]   (run from the engine root)\n";
        return 2;
    }

    const fs::path projectRoot = fs::absolute(argv[1]);
    if (!fs::is_directory(projectRoot))
    {
        std::cerr << "not a directory: " << projectRoot.string() << "\n";
        return 2;
    }

    Engine &engine = Engine::get();
    engine.InitHeadless();

    Logger::get().SetCallback([](LogLevel level, const std::string &message) {
        if (level == LogLevel::Error)
            g_log.errors.push_back(message);
        else if (level == LogLevel::Warning)
            g_log.warnings.push_back(message);
    });

    std::vector<FileResult> results;

    {
        FileResult open;
        open.label = "open   project (build + load scripts)";
        if (!engine.OpenProject(projectRoot.string()))
            open.failures.push_back("OpenProject failed");
        CollectLog(open, "open");
        results.push_back(open);
    }

    if (results.back().failures.empty())
    {
        const fs::path outDir = SceneManager::get().ResolveProjectPath("Generated/ProjectCheck");
        fs::remove_all(outDir);

        for (const std::string &scene : SceneManager::get().GetAvailableScenes())
            results.push_back(CheckScene(scene, outDir));

        std::vector<fs::path> prefabs;
        for (const auto &entry : fs::directory_iterator(SceneManager::get().GetPrefabDirectory()))
            if (entry.path().extension() == ".prefab")
                prefabs.push_back(entry.path());
        std::sort(prefabs.begin(), prefabs.end());
        for (const fs::path &prefab : prefabs)
            results.push_back(CheckPrefab(prefab, outDir));

        ClearScene();

        try
        {
            results.push_back(CheckReferenceFields());
        }
        catch (const std::exception &e)
        {
            ClearScene();
            results.push_back({"engine reference fields (Handle<T>, lists)", {std::string("threw: ") + e.what()}, {}});
        }

        try
        {
            results.push_back(CheckEditorCommands());
        }
        catch (const std::exception &e)
        {
            ClearScene();
            results.push_back({"engine move/scale commands (UI and world)", {std::string("threw: ") + e.what()}, {}});
        }

        if (!exportDir.empty())
        {
            FileResult exported;
            exported.label = "export (" + exportConfiguration + ") " + exportDir;
            ProjectExporter::Settings settings;
            settings.gameName = "Check Game";
            settings.executableName = "Check Game"; // contains a space on purpose
            const std::vector<std::string> scenes = SceneManager::get().GetAvailableScenes();
            settings.startupScene = scenes.empty() ? std::string() : scenes.front();
            settings.outputDirectory = fs::absolute(exportDir);
            settings.configuration = exportConfiguration;
            g_log.Clear();
            if (!ProjectExporter::Export(projectRoot, settings))
                exported.failures.push_back("ProjectExporter::Export failed");
            CollectLog(exported, "export");
            const fs::path exe = fs::absolute(exportDir) / Platform::ExecutableFileName("Check Game");
            if (!fs::exists(exe))
                exported.failures.push_back("no '" + exe.filename().string() + "' in the export folder");
            results.push_back(exported);

            // Run the exported game for a couple of seconds, hidden, from
            // the engine root (not its own folder, to check it finds its files
            // anyway). It must start, play and exit cleanly.
            if (fs::exists(exe))
            {
                FileResult ran;
                ran.label = "run exported game";
                const int exitCode = RunExportedGame(exe, 120);
                if (exitCode != 0)
                    ran.failures.push_back("exited with code " + std::to_string(exitCode) +
                                           " (see runtime.log in the export folder)");
                results.push_back(ran);
            }
        }
    }

    Logger::get().SetCallback(nullptr);
    engine.Shutdown();

    // ---- report ----
    int failed = 0;
    std::cout << "\n================ Project check: " << projectRoot.string() << " ================\n";
    for (const auto &r : results)
    {
        const bool ok = r.failures.empty();
        failed += ok ? 0 : 1;
        std::cout << (ok ? "PASS  " : "FAIL  ") << r.label;
        if (!r.notes.empty())
            std::cout << "   (" << r.notes.size() << " note" << (r.notes.size() == 1 ? "" : "s") << ")";
        std::cout << "\n";
        for (const auto &f : r.failures)
            std::cout << "        x " << f << "\n";
        for (const auto &n : r.notes)
            std::cout << "        - " << n << "\n";
    }
    std::cout << "\n" << (results.size() - failed) << "/" << results.size() << " passed\n";

    return failed == 0 ? 0 : 1;
}
