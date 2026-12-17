// Hot reload, end to end: the real script compiler (Python, CMake, the
// compiler), the module loader (LoadLibrary / dlopen of live copies) and the
// editor's reload (snapshot the scene, swap the module, restore the scene).
// Uses the fixture project in Tests/Fixtures/HotReloadProject; slow (it
// compiles the scripts several times), labelled "slow" in CTest.

#include "IntegrationTest.h"
#include "HeadlessEngine.h"

#include <fstream>
#include <regex>
#include <sstream>

#include "ComponentRegistry.h"
#include "EditorApp.h"
#include "Entity.h"
#include "ProjectModuleLoader.h"

namespace fs = std::filesystem;

namespace
{
    // The Counter script's "ticks" field, as the scene would save it (-1 if
    // the entity or component is missing).
    int Ticks(Entity *entity)
    {
        if (!entity)
            return -1;
        for (const auto &component : entity->GetSerializedComponents())
        {
            if (component.GetType() != "Counter")
                continue;
            const auto &fields = component.GetFields();
            const auto it = fields.find("ticks");
            return it != fields.end() && it->second.is_number_integer() ? it->second.get<int>() : -1;
        }
        return -1;
    }

    // Replace the line "static const int kStep = N;" in the copied script.
    void WriteStep(const fs::path &script, const std::string &replacement)
    {
        std::stringstream source;
        source << std::ifstream(script).rdbuf();
        const std::string updated =
            std::regex_replace(source.str(), std::regex(R"(static const int kStep = [^\n]*)"), replacement);
        std::ofstream(script, std::ios::trunc) << updated;
    }
}

INTEGRATION_TEST(HotReloadKeepsTheSceneAndRunsTheNewCode)
{
    HeadlessEngine h("HotReloadKeepsTheSceneAndRunsTheNewCode");
    fs::copy("Tests/Fixtures/HotReloadProject", h.ProjectRoot(), fs::copy_options::recursive);
    const fs::path script = h.ProjectRoot() / "Assets/Scripts/Counter.cpp";
    EditorApp &editor = EditorApp::get();

    // Opening the project compiles and loads the scripts.
    if (!CHECK(editor.OpenProject(h.ProjectRoot().string())))
        return;
    ProjectModuleLoader *loader = h.engine().GetProjectModuleLoader();
    CHECK(loader->HasLoadedModule());

    Entity *entity = new Entity("Counter Entity");
    if (!CHECK(ComponentRegistry::get().AddByName(entity, "Counter")))
        return;
    h.Spawn(entity);
    const std::string guid = entity->GetGUID();
    h.engine().StepGameplay(1.f / 60.f);
    CHECK(Ticks(entity) == 1);

    // Change the code: the scene comes back (same entity, same field value)
    // and runs the new code.
    WriteStep(script, "static const int kStep = 10;");
    CHECK(editor.ReloadProjectScripts());
    CHECK(!editor.IsRecompiling());
    entity = h.Find("Counter Entity");
    if (!CHECK(entity != nullptr))
        return;
    CHECK(entity->GetGUID() == guid);
    CHECK(Ticks(entity) == 1);
    h.engine().StepGameplay(1.f / 60.f);
    CHECK(Ticks(entity) == 11);

    // A compile error: the reload fails, the old module and the scene stay.
    WriteStep(script, "static const int kStep = ;");
    CHECK(!editor.ReloadProjectScripts());
    CHECK(loader->LastCompileFailed());
    CHECK(loader->HasLoadedModule());
    entity = h.Find("Counter Entity");
    CHECK(Ticks(entity) == 11);
    h.engine().StepGameplay(1.f / 60.f);
    CHECK(Ticks(entity) == 21); // still the old code

    // Fixing it reloads normally again.
    WriteStep(script, "static const int kStep = 100;");
    CHECK(editor.ReloadProjectScripts());
    CHECK(!loader->LastCompileFailed());
    entity = h.Find("Counter Entity");
    CHECK(Ticks(entity) == 21);
    h.engine().StepGameplay(1.f / 60.f);
    CHECK(Ticks(entity) == 121);
}
