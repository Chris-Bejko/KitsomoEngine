#include "ComponentTypeRegistry.h"
#include "CommandHistory.h"
#include "EntityClipboard.h"
#include "EventSystem.h"
#include "GUIDGenerator.h"
#include "Logger.h"
#include "Prefab.h"
#include "SerializedComponent.h"
#include "SerializedEntity.h"
#include "SystemManager.h"
#include "Vector2.h"
#include "GUIDRemap.h"
#include "FixedTimestep.h"
#include "BroadphaseGrid.h"
#include "PrimitiveField.h"
#include "MathVectorField.h"
#include "DynamicVectorField.h"
#include "SceneFormat.h"
#include "ExportSafety.h"
#include "Component.h"
#include "Handle.h"
#include "AssetReference.h"
#include <memory>
#include <vector>
#include <fstream>

#include <cmath>
#include <limits>
#include <cstring>
#include <filesystem>
#include <iostream>
#include <regex>
#include <string>
#include <typeindex>
#include <unordered_set>

struct UnitTestUnregisteredType {};

namespace
{
    class TestComponentA {};
    class TestComponentC {};
    class TestComponentB {};

    struct ScoreEvent
    {
        int amount;
    };

    struct HealthEvent
    {
        int amount;
    };

    class CounterCommand final : public Command
    {
    public:
        CounterCommand(int& counter, int amount, std::string description)
            : counter(counter), amount(amount), description(std::move(description))
        {
        }

        void Execute() override
        {
            counter += amount;
        }

        void Undo() override
        {
            counter -= amount;
        }

        std::string GetDescription() const override
        {
            return description;
        }

    private:
        int& counter;
        int amount;
        std::string description;
    };

    class RecordingSystem final : public System
    {
    public:
        explicit RecordingSystem(int& updateCount)
            : updateCount(updateCount)
        {
        }

        void Update() override
        {
            ++updateCount;
        }

    private:
        int& updateCount;
    };

    class TestAssetReference final : public AssetReference
    {
    public:
        using AssetReference::AssetReference;

        bool Load() override
        {
            ++loadCount;
            loaded = HasPath();
            return HasPath();
        }

        void Unload() override
        {
            ++unloadCount;
            loaded = false;
        }

        bool IsLoaded() const override
        {
            return loaded;
        }

        std::filesystem::path Resolve(const std::string& assetPath)
        {
            return ResolvePath(assetPath);
        }

        int loadCount = 0;
        int unloadCount = 0;

    private:
        bool loaded = false;
    };

    int failures = 0;

    void Check(bool condition, const char* expression, const char* testName)
    {
        if (condition)
            return;

        ++failures;
        std::cerr << "FAILED: " << testName << " - " << expression << '\n';
    }

#define CHECK(testName, ...) Check((__VA_ARGS__), #__VA_ARGS__, testName)

    bool NearlyEqual(float actual, float expected)
    {
        return std::fabs(actual - expected) < 0.0001f;
    }

    void RegistersAndFindsAName()
    {
        const char* testName = "RegistersAndFindsAName";
        auto& registry = ComponentTypeRegistry::get();
        const std::string name = "UnitTestComponent_RegistersAndFindsAName";

        const ComponentID createdID = registry.GetOrCreateID(name);

        CHECK(testName, createdID != INVALID_COMPONENT_ID);
        CHECK(testName, registry.GetID(name) == createdID);
        CHECK(testName, registry.GetOrCreateID(name) == createdID);
    }

    void UnknownNamesAreInvalid()
    {
        const char* testName = "UnknownNamesAreInvalid";
        auto& registry = ComponentTypeRegistry::get();

        CHECK(testName, registry.GetID("UnitTestComponent_DoesNotExist") == INVALID_COMPONENT_ID);
    }

    void AssociatesAndUnregistersTypes()
    {
        const char* testName = "AssociatesAndUnregistersTypes";
        auto& registry = ComponentTypeRegistry::get();
        const ComponentID componentID = registry.GetOrCreateID("UnitTestComponent_AssociatesAndUnregistersTypes");

        registry.AssociateType<TestComponentA>(componentID);

        CHECK(testName, registry.GetID<TestComponentA>() == componentID);
        CHECK(testName, getComponentTypeID<TestComponentA>() == componentID);

        registry.UnregisterProjectTypes({std::type_index(typeid(TestComponentA))});

        CHECK(testName, registry.GetID<TestComponentA>() == INVALID_COMPONENT_ID);
        CHECK(testName, registry.GetID<TestComponentB>() == INVALID_COMPONENT_ID);
    }

    void ComponentRegistryStopsAtItsCapacity()
    {
        const char* testName = "ComponentRegistryStopsAtItsCapacity";
        auto& registry = ComponentTypeRegistry::get();
        std::size_t registeredCount = 0;

        while (registry.GetOrCreateID("UnitTestCapacity_" + std::to_string(registeredCount)) != INVALID_COMPONENT_ID)
        {
            ++registeredCount;
        }

        CHECK(testName, registeredCount <= maxComponents);
        CHECK(testName, registry.GetOrCreateID("UnitTestCapacity_Overflow") == INVALID_COMPONENT_ID);
    }

    void Vector2ArithmeticAndComparison()
    {
        const char* testName = "Vector2ArithmeticAndComparison";
        const Vector2I left(3, -2);
        const Vector2I right(4, 5);

        CHECK(testName, left + right == Vector2I(7, 3));
        CHECK(testName, left - right == Vector2I(-1, -7));
        CHECK(testName, left * 3 == Vector2I(9, -6));
        CHECK(testName, left / 2 == Vector2I(1, -1));
        CHECK(testName, left / 0 == Vector2I());
        CHECK(testName, left != right);

        Vector2I mutableVector(1, 2);
        mutableVector += Vector2I(3, 4);
        mutableVector -= Vector2I(1, 5);
        mutableVector *= 2;
        CHECK(testName, mutableVector == Vector2I(6, 2));
    }

    void VectorMathProducesExpectedResults()
    {
        const char* testName = "VectorMathProducesExpectedResults";
        const Vector2F vector(3.0f, 4.0f);
        const Vector2F other(6.0f, 8.0f);
        const Vector2F normalized = vector.normalized();

        CHECK(testName, NearlyEqual(vector.magnitudeSq(), 25.0f));
        CHECK(testName, NearlyEqual(vector.magnitude(), 5.0f));
        CHECK(testName, NearlyEqual(vector.dot(other), 50.0f));
        CHECK(testName, NearlyEqual(vector.distance(other), 5.0f));
        CHECK(testName, NearlyEqual(normalized.x, 0.6f));
        CHECK(testName, NearlyEqual(normalized.y, 0.8f));
        CHECK(testName, Vector2F().normalized() == Vector2F());
        CHECK(testName, vector.lerp(other, 0.5f) == Vector2F(4.5f, 6.0f));
        CHECK(testName, vector.toString() == "(3.000000, 4.000000)");
    }

    void Vector3AndVector4SupportCoreOperations()
    {
        const char* testName = "Vector3AndVector4SupportCoreOperations";
        const Vector3I xAxis(1, 0, 0);
        const Vector3I yAxis(0, 1, 0);
        const Vector4I vector(1, 2, 3, 4);

        CHECK(testName, xAxis.cross(yAxis) == Vector3I(0, 0, 1));
        CHECK(testName, Vector3I(1, 2, 3) + Vector3I(4, 5, 6) == Vector3I(5, 7, 9));
        CHECK(testName, vector * 2 == Vector4I(2, 4, 6, 8));
        CHECK(testName, vector / 0 == Vector4I());
    }

    void GuidGenerationUsesRfc4122VersionFourFormat()
    {
        const char* testName = "GuidGenerationUsesRfc4122VersionFourFormat";
        const std::regex guidPattern("^[0-9a-f]{8}-[0-9a-f]{4}-4[0-9a-f]{3}-[89ab][0-9a-f]{3}-[0-9a-f]{12}$");
        std::unordered_set<std::string> generatedGUIDs;

        for (int index = 0; index < 100; ++index)
        {
            const std::string guid = EngineGUID::Generate();
            CHECK(testName, std::regex_match(guid, guidPattern));
            generatedGUIDs.insert(guid);
        }

        CHECK(testName, generatedGUIDs.size() == 100);
    }

    void CommandHistoryExecutesUndoesAndRedoes()
    {
        const char* testName = "CommandHistoryExecutesUndoesAndRedoes";
        auto& history = CommandHistory::get();
        history.Clear();
        int counter = 0;

        history.Execute(std::make_unique<CounterCommand>(counter, 4, "Add four"));
        CHECK(testName, counter == 4);
        CHECK(testName, history.CanUndo());
        CHECK(testName, !history.CanRedo());
        CHECK(testName, history.GetUndoDescription() == "Add four");

        history.Undo();
        CHECK(testName, counter == 0);
        CHECK(testName, !history.CanUndo());
        CHECK(testName, history.CanRedo());
        CHECK(testName, history.GetRedoDescription() == "Add four");

        history.Redo();
        CHECK(testName, counter == 4);
        CHECK(testName, history.CanUndo());
        CHECK(testName, !history.CanRedo());

        history.Undo();
        history.Execute(std::make_unique<CounterCommand>(counter, 2, "Add two"));
        CHECK(testName, counter == 2);
        CHECK(testName, !history.CanRedo());
        CHECK(testName, history.GetUndoDescription() == "Add two");

        history.Clear();
        CHECK(testName, !history.CanUndo());
        CHECK(testName, !history.CanRedo());
        CHECK(testName, history.GetUndoDescription().empty());
        CHECK(testName, history.GetRedoDescription().empty());
    }

    void EventSystemDispatchesAndUnsubscribesSafely()
    {
        const char* testName = "EventSystemDispatchesAndUnsubscribesSafely";
        auto& events = EventSystem::get();
        events.Clear();
        int firstTotal = 0;
        int secondTotal = 0;
        int lateTotal = 0;
        EventSystem::CallbackId secondListener = 0;

        events.Subscribe<ScoreEvent>([&](const ScoreEvent& event)
        {
            firstTotal += event.amount;
            events.Unsubscribe<ScoreEvent>(secondListener);
            events.Subscribe<ScoreEvent>([&](const ScoreEvent& nextEvent)
            {
                lateTotal += nextEvent.amount;
            });
        });
        secondListener = events.Subscribe<ScoreEvent>([&](const ScoreEvent& event)
        {
            secondTotal += event.amount;
        });

        events.Fire(ScoreEvent{3});
        CHECK(testName, firstTotal == 3);
        CHECK(testName, secondTotal == 0);
        CHECK(testName, lateTotal == 0);

        events.Fire(ScoreEvent{2});
        CHECK(testName, firstTotal == 5);
        CHECK(testName, secondTotal == 0);
        CHECK(testName, lateTotal == 2);
        events.Clear();
    }

    void EventSystemKeepsEventChannelsIndependent()
    {
        const char* testName = "EventSystemKeepsEventChannelsIndependent";
        auto& events = EventSystem::get();
        events.Clear();
        int scoreTotal = 0;
        int healthTotal = 0;

        events.Subscribe<ScoreEvent>([&](const ScoreEvent& event)
        {
            scoreTotal += event.amount;
        });
        events.Subscribe<HealthEvent>([&](const HealthEvent& event)
        {
            healthTotal += event.amount;
        });

        events.Fire(ScoreEvent{7});
        CHECK(testName, scoreTotal == 7);
        CHECK(testName, healthTotal == 0);

        events.Fire(HealthEvent{4});
        CHECK(testName, scoreTotal == 7);
        CHECK(testName, healthTotal == 4);
        events.Clear();
    }

    void SerializationPreservesEntityAndComponentData()
    {
        const char* testName = "SerializationPreservesEntityAndComponentData";
        SerializedComponent sprite("Sprite", "component-guid");
        sprite.AddSerializedField("texture", "Assets/Textures/player.png");
        sprite.AddSerializedField("layer", "3");
        sprite.AddSerializedField("layer", "4");

        CHECK(testName, sprite.GetType() == "Sprite");
        CHECK(testName, sprite.GetGUID() == "component-guid");
        CHECK(testName, sprite.GetFields().size() == 2);
        CHECK(testName, sprite.GetFields().at("layer") == "4");

        SerializedEntity entity("Player", "entity-guid");
        entity.SetParentGUID("parent-guid");
        entity.AddComponent(sprite);
        entity.AddComponent(SerializedComponent("Rigidbody", "body-guid"));

        CHECK(testName, entity.GetName() == "Player");
        CHECK(testName, entity.GetGUID() == "entity-guid");
        CHECK(testName, entity.HasParent());
        CHECK(testName, entity.GetParentGUID() == "parent-guid");
        CHECK(testName, entity.GetComponents().size() == 2);
        CHECK(testName, entity.GetComponents().at(0).GetFields().at("texture") == "Assets/Textures/player.png");

        entity.SetParentGUID("");
        entity.SetName("RenamedPlayer");
        entity.SetGUID("new-entity-guid");
        CHECK(testName, !entity.HasParent());
        CHECK(testName, entity.GetName() == "RenamedPlayer");
        CHECK(testName, entity.GetGUID() == "new-entity-guid");
    }

    void LoggerDeliversLevelAndMessageToCallback()
    {
        const char* testName = "LoggerDeliversLevelAndMessageToCallback";
        auto& logger = Logger::get();
        int callbackCount = 0;
        LogLevel receivedLevel = LogLevel::Info;
        std::string receivedMessage;

        logger.SetCallback([&](LogLevel level, const std::string& message)
        {
            ++callbackCount;
            receivedLevel = level;
            receivedMessage = message;
        });
        logger.Log(LogLevel::Warning, "unit-test-message-", 42);
        logger.SetCallback({});

        CHECK(testName, callbackCount == 1);
        CHECK(testName, receivedLevel == LogLevel::Warning);
        CHECK(testName, receivedMessage.find("[WARNING]") != std::string::npos);
        CHECK(testName, receivedMessage.find("unit-test-message-42") != std::string::npos);
    }

    void ClipboardCopiesAndClearsSerializedEntities()
    {
        const char* testName = "ClipboardCopiesAndClearsSerializedEntities";
        auto& clipboard = EntityClipboard::get();
        clipboard.Clear();

        SerializedEntityClipboard source;
        source.name = "Copied Entity";
        SerializedComponent component("Sprite", "sprite-guid");
        component.AddSerializedField("texture", "Assets/Textures/player.png");
        source.components.push_back(component);

        clipboard.Copy(source);
        source.name = "Changed Source";
        source.components.front().AddSerializedField("texture", "Assets/Textures/changed.png");
        const SerializedEntityClipboard copied = clipboard.GetClipboard();

        CHECK(testName, clipboard.HasContent());
        CHECK(testName, copied.name == "Copied Entity");
        CHECK(testName, copied.components.size() == 1);
        CHECK(testName, copied.components.front().GetType() == "Sprite");
        CHECK(testName, copied.components.front().GetFields().at("texture") == "Assets/Textures/player.png");

        clipboard.Clear();
        const SerializedEntityClipboard cleared = clipboard.GetClipboard();
        CHECK(testName, !clipboard.HasContent());
        CHECK(testName, cleared.name.empty());
        CHECK(testName, cleared.components.empty());
    }

    void SystemsUpdateRegisteredSystems()
    {
        const char* testName = "SystemsUpdateRegisteredSystems";
        int firstUpdates = 0;
        int secondUpdates = 0;
        auto& systems = SystemsManager::get();

        systems.AddSystem(new RecordingSystem(firstUpdates));
        systems.AddSystem(new RecordingSystem(secondUpdates));
        systems.Update();
        systems.Update();

        CHECK(testName, firstUpdates == 2);
        CHECK(testName, secondUpdates == 2);
    }

    void AssetsMaintainReferenceLifecycleAndPaths()
    {
        const char* testName = "AssetsMaintainReferenceLifecycleAndPaths";
        TestAssetReference asset;

        CHECK(testName, !asset.HasPath());
        CHECK(testName, asset.GetName().empty());
        asset.SetPath("Assets/Textures/player.png");
        CHECK(testName, asset.HasPath());
        CHECK(testName, asset.GetPath() == "Assets/Textures/player.png");
        CHECK(testName, asset.GetName() == "player.png");
        CHECK(testName, asset.unloadCount == 1);
        CHECK(testName, asset.loadCount == 1);
        CHECK(testName, asset.IsLoaded());

        const auto expectedPath = std::filesystem::current_path() / "Assets/Textures/player.png";
        CHECK(testName, asset.Resolve("Assets/Textures/player.png") == expectedPath);
        CHECK(testName, asset.Resolve(expectedPath.string()) == expectedPath);

        asset.SetPath("");
        CHECK(testName, !asset.HasPath());
        CHECK(testName, asset.unloadCount == 2);
        CHECK(testName, asset.loadCount == 1);

        Prefab prefab("Assets/Prefabs/player.prefab");
        CHECK(testName, prefab.HasPath());
        CHECK(testName, prefab.GetName() == "player.prefab");
        CHECK(testName, prefab.IsLoaded());
    }

    void TypeNameUsesRegisteredNameOrStripsPrefix()
    {
        const char* testName = "Registry.TypeNameUsesRegisteredNameOrStripsPrefix";
        auto& registry = ComponentTypeRegistry::get();

        const ComponentID id = registry.GetOrCreateID("UnitTestNamedComponent");
        registry.AssociateType<TestComponentA>(id);

        CHECK(testName, registry.GetTypeName(typeid(TestComponentA)) == "UnitTestNamedComponent");
        CHECK(testName, registry.GetName(id) == "UnitTestNamedComponent");
        CHECK(testName, registry.GetName(INVALID_COMPONENT_ID).empty());
#ifdef _MSC_VER
        CHECK(testName, registry.GetTypeName(typeid(UnitTestUnregisteredType)) == "UnitTestUnregisteredType");
#endif

        registry.UnregisterProjectTypes({std::type_index(typeid(TestComponentA))});
    }

    void ProjectTypesAreDroppedButIdsAreKept()
    {
        const char* testName = "Registry.ProjectTypesAreDroppedButIdsAreKept";
        auto& registry = ComponentTypeRegistry::get();

        const ComponentID id = registry.GetOrCreateID("UnitTestProjectComponent");
        registry.AssociateProjectType<TestComponentC>(id);
        CHECK(testName, registry.GetID<TestComponentC>() == id);

        registry.UnregisterAllProjectTypes();
        CHECK(testName, registry.GetID<TestComponentC>() == INVALID_COMPONENT_ID);
        // Same name maps to the same ID after a reload.
        CHECK(testName, registry.GetOrCreateID("UnitTestProjectComponent") == id);
    }

    std::vector<SerializedEntity> MakePrefabData()
    {
        // root (with a ref to its own child's component and to a scene entity) + child
        SerializedEntity root("Root", "root-guid");
        SerializedComponent rootComp("Spawner", "root-comp-guid");
        rootComp.AddSerializedField("childSprite", "child-guid|child-comp-guid");
        rootComp.AddSerializedField("target", "scene-entity-guid");
        rootComp.AddSerializedField("speed", "5");
        rootComp.AddSerializedField("childSpriteTyped", nlohmann::json{{"entity", "child-guid"}, {"component", "child-comp-guid"}});
        root.AddComponent(rootComp);

        SerializedEntity child("Child", "child-guid");
        child.SetParentGUID("root-guid");
        child.AddComponent(SerializedComponent("Sprite", "child-comp-guid"));

        return {root, child};
    }

    void PrefabInstancesGetUniqueGuids()
    {
        const char* testName = "Prefab.InstancesGetUniqueGuidsAndInternalRefs";

        int counter = 0;
        auto generate = [&counter] { return "new-" + std::to_string(++counter); };

        auto first = MakePrefabData();
        auto second = MakePrefabData();
        RemapGUIDs(first, generate);
        RemapGUIDs(second, generate);

        // Every GUID is fresh, and the two instances share none.
        std::unordered_set<std::string> seen;
        for (auto* instance : {&first, &second})
        {
            for (auto& entity : *instance)
            {
                CHECK(testName, entity.GetGUID().rfind("new-", 0) == 0);
                CHECK(testName, seen.insert(entity.GetGUID()).second);
                for (auto& component : entity.GetComponents())
                    CHECK(testName, seen.insert(component.GetGUID()).second);
            }
        }

        // Hierarchy and references inside the instance follow the new GUIDs.
        const auto& root = first[0];
        const auto& child = first[1];
        CHECK(testName, child.GetParentGUID() == root.GetGUID());
        const auto& fields = root.GetComponents()[0].GetFields();
        CHECK(testName, fields.at("childSprite") == child.GetGUID() + "|" + child.GetComponents()[0].GetGUID());
        CHECK(testName, fields.at("childSpriteTyped")["entity"] == child.GetGUID());
        CHECK(testName, fields.at("childSpriteTyped")["component"] == child.GetComponents()[0].GetGUID());

        // References outside the instance and plain values are untouched.
        CHECK(testName, fields.at("target") == "scene-entity-guid");
        CHECK(testName, fields.at("speed") == "5");
    }

    void FixedTimestepRunsStepsIndependentOfFrameRate()
    {
        const char* testName = "Timestep.RunsStepsIndependentOfFrameRate";

        // Use a power-of-two step so the float sums are exact.
        const float step = 1.f / 64.f;

        // 1 second at 256 fps and at 32 fps must both produce 64 steps.
        FixedTimestep fast(step, 5);
        int fastSteps = 0;
        for (int i = 0; i < 256; ++i)
            fastSteps += fast.Advance(1.f / 256.f);

        FixedTimestep slow(step, 5);
        int slowSteps = 0;
        for (int i = 0; i < 32; ++i)
            slowSteps += slow.Advance(1.f / 32.f);

        CHECK(testName, fastSteps == 64);
        CHECK(testName, slowSteps == 64);

        // Partial step accumulates and is reported as alpha.
        FixedTimestep partial(step, 5);
        CHECK(testName, partial.Advance(step / 2.f) == 0);
        CHECK(testName, NearlyEqual(partial.Alpha(), 0.5f));
        CHECK(testName, partial.Advance(step / 2.f) == 1);
        CHECK(testName, NearlyEqual(partial.Alpha(), 0.f));
    }

    void FixedTimestepCapsStepsAndDropsBacklog()
    {
        const char* testName = "Timestep.CapsStepsAndDropsBacklog";
        const float step = 1.f / 64.f;

        // A 1-second hitch would be 64 steps; it is capped and the rest dropped.
        FixedTimestep timestep(step, 5);
        CHECK(testName, timestep.Advance(1.f) == 5);
        CHECK(testName, timestep.Alpha() < 1.f);
        CHECK(testName, timestep.Advance(0.f) == 0);

        // Negative/zero frame times never step; Reset clears progress.
        CHECK(testName, timestep.Advance(-1.f) == 0);
        timestep.Advance(step * 0.75f);
        timestep.Reset();
        CHECK(testName, NearlyEqual(timestep.Alpha(), 0.f));

        // Invalid steps are ignored.
        timestep.SetStep(0.f);
        CHECK(testName, NearlyEqual(timestep.GetStep(), step));
    }

    // Reference answer: every overlapping pair, brute force.
    std::vector<std::pair<std::uint32_t, std::uint32_t>> BruteForcePairs(const std::vector<BroadphaseBox>& boxes)
    {
        std::vector<std::pair<std::uint32_t, std::uint32_t>> result;
        for (std::uint32_t i = 0; i < boxes.size(); ++i)
            for (std::uint32_t j = i + 1; j < boxes.size(); ++j)
                if (BroadphaseGrid::Overlap(boxes[i], boxes[j]))
                    result.emplace_back(i, j);
        return result;
    }

    void BroadphaseFindsOverlapsOnce()
    {
        const char* testName = "Broadphase.FindsOverlapsOnceAndSkipsFarBoxes";
        BroadphaseGrid grid(10.f);

        const std::vector<BroadphaseBox> boxes = {
            {0, 0, 5, 5},        // 0: overlaps 1
            {4, 4, 8, 8},        // 1
            {100, 100, 105, 105},// 2: far away, overlaps nothing
            {-25, -5, 25, 5},    // 3: spans 12 cells; overlaps 0, 1 and 4
            {5, 0, 9, 3},        // 4: only touches 0's edge (no overlap), below 1; overlaps 3
        };

        const auto& pairs = grid.FindPairs(boxes);
        CHECK(testName, pairs == BruteForcePairs(boxes));

        // No pair involves the far box.
        for (const auto& [i, j] : pairs)
            CHECK(testName, i != 2 && j != 2);
    }

    void BroadphaseMatchesBruteForce()
    {
        const char* testName = "Broadphase.MatchesBruteForceIncludingLargeAndInvalidBoxes";
        BroadphaseGrid grid(16.f);

        // Deterministic pseudo-random scene, including negative coordinates.
        std::vector<BroadphaseBox> boxes;
        unsigned state = 12345u;
        auto next = [&state] { state = state * 1103515245u + 12345u; return (state >> 8) % 1000; };
        for (int i = 0; i < 300; ++i)
        {
            const float x = static_cast<float>(next()) - 500.f;
            const float y = static_cast<float>(next()) - 500.f;
            const float w = 1.f + static_cast<float>(next() % 40);
            const float h = 1.f + static_cast<float>(next() % 40);
            boxes.push_back({x, y, x + w, y + h});
        }
        boxes.push_back({-600, -600, 600, 600}); // huge: goes in the "large" list
        boxes.push_back({-600, 0, 600, 1});      // also large

        CHECK(testName, grid.FindPairs(boxes) == BruteForcePairs(boxes));

        // Invalid boxes are ignored rather than poisoning the grid.
        std::vector<BroadphaseBox> withInvalid = {{0, 0, 2, 2}, {1, 1, 3, 3}, {5, 5, 1, 1},
                                                  {0, 0, std::numeric_limits<float>::infinity(), 1}};
        const auto& filtered = grid.FindPairs(withInvalid);
        CHECK(testName, filtered.size() == 1);
        CHECK(testName, filtered.size() == 1 && filtered[0] == std::make_pair(0u, 1u));
    }

    void FieldsTypedRoundTripAndLegacyStrings()
    {
        const char* testName = "Fields.TypedRoundTripAndLegacyStrings";
        using json = nlohmann::json;

        int i = 7;
        float f = 0.05f;
        bool b = true;
        std::string s = "hello";
        unsigned int u = 3;
        Vector2F v(1.5f, -2.f);
        std::vector<int> ints{1, 2, 3};
        std::vector<Vector2F> points{Vector2F(1.f, 2.f)};

        PrimitiveField<int> intField("i", &i);
        PrimitiveField<float> floatField("f", &f);
        PrimitiveField<bool> boolField("b", &b);
        PrimitiveField<std::string> stringField("s", &s);
        PrimitiveField<unsigned int> uintField("u", &u);
        MathVectorField<float, Vector2F> vecField("v", &v);
        DynamicVectorField<int> intsField("ints", &ints);
        DynamicVectorField<Vector2F> pointsField("points", &points);

        // Written as typed JSON, not strings.
        CHECK(testName, intField.Serialize() == json(7));
        CHECK(testName, floatField.Serialize().dump() == "0.05"); // shortest round-trip text
        CHECK(testName, boolField.Serialize() == json(true));
        CHECK(testName, stringField.Serialize() == json("hello"));
        CHECK(testName, vecField.Serialize() == json::array({1.5, -2.0}));
        CHECK(testName, intsField.Serialize() == json::array({1, 2, 3}));
        CHECK(testName, pointsField.Serialize() == json::parse("[[1.0, 2.0]]"));
        CHECK(testName, std::string(vecField.GetTypeName()) == "vec2f");
        CHECK(testName, std::string(intsField.GetTypeName()) == "list<int>");

        // Typed values read back.
        CHECK(testName, intField.Deserialize(json(-4)) && i == -4);
        CHECK(testName, floatField.Deserialize(json(2.5)) && NearlyEqual(f, 2.5f));
        CHECK(testName, boolField.Deserialize(json(false)) && !b);
        CHECK(testName, uintField.Deserialize(json(9)) && u == 9);
        CHECK(testName, vecField.Deserialize(json::array({3, 4})) && v == Vector2F(3.f, 4.f));
        CHECK(testName, intsField.Deserialize(json::array({5})) && ints == std::vector<int>{5});

        // Legacy v1 strings still load.
        CHECK(testName, intField.Deserialize(json("12")) && i == 12);
        CHECK(testName, floatField.Deserialize(json("0.500000")) && NearlyEqual(f, 0.5f));
        CHECK(testName, boolField.Deserialize(json("1")) && b);
        CHECK(testName, boolField.Deserialize(json("0")) && !b);
        CHECK(testName, vecField.Deserialize(json("1.000000|2.000000")) && v == Vector2F(1.f, 2.f));
        CHECK(testName, intsField.Deserialize(json("4;5;6")) && ints == std::vector<int>({4, 5, 6}));
        CHECK(testName, pointsField.Deserialize(json("1|2;3|4")) && points.size() == 2 && points[1] == Vector2F(3.f, 4.f));
    }

    void FieldsRejectMismatchAndKeepValue()
    {
        const char* testName = "Fields.RejectMismatchAndKeepValue";
        using json = nlohmann::json;

        int i = 7;
        float f = 1.f;
        bool b = true;
        unsigned int u = 3;
        Vector2F v(1.f, 2.f);
        std::vector<int> ints{1};

        PrimitiveField<int> intField("i", &i);
        PrimitiveField<float> floatField("f", &f);
        PrimitiveField<bool> boolField("b", &b);
        PrimitiveField<unsigned int> uintField("u", &u);
        MathVectorField<float, Vector2F> vecField("v", &v);
        DynamicVectorField<int> intsField("ints", &ints);

        // Typos and type changes fail loudly and leave the value alone
        // (previously "5x" became 5 and an unparsable value became 0).
        CHECK(testName, !intField.Deserialize(json("5x")) && i == 7);
        CHECK(testName, !intField.Deserialize(json("")) && i == 7);
        CHECK(testName, !intField.Deserialize(json(2.5)) && i == 7);
        CHECK(testName, !floatField.Deserialize(json::object()) && NearlyEqual(f, 1.f));
        CHECK(testName, !boolField.Deserialize(json("maybe")) && b);
        CHECK(testName, !uintField.Deserialize(json("-3")) && u == 3);
        CHECK(testName, !uintField.Deserialize(json(-3)) && u == 3);
        CHECK(testName, !vecField.Deserialize(json::array({1})) && v == Vector2F(1.f, 2.f));
        CHECK(testName, !vecField.Deserialize(json("1|2|3")) && v == Vector2F(1.f, 2.f));
        CHECK(testName, !intsField.Deserialize(json::array({1, "two"})) && ints == std::vector<int>{1});
    }

    void SceneFormatMigratesOldAndRejectsNewer()
    {
        const char* testName = "SceneFormat.MigratesOldAndRejectsNewer";
        using json = nlohmann::json;
        std::string error;

        // The registered migrations cover every version step.
        CHECK(testName, SceneFormat::Migrations().size() == static_cast<size_t>(SceneFormat::kCurrentVersion - 1));

        // v1: bare array of entities.
        json v1 = json::parse(R"([{"name": "Player", "components": [{"type": "Transform", "fields": {"position.x": "5"}}]}])");
        CHECK(testName, SceneFormat::VersionOf(v1) == 1);
        CHECK(testName, SceneFormat::Migrate(v1, error));
        CHECK(testName, v1["version"] == SceneFormat::kCurrentVersion);
        CHECK(testName, v1["format"] == SceneFormat::kFormatName);
        CHECK(testName, v1["entities"].size() == 1 && v1["entities"][0]["name"] == "Player");

        // Very old single-entity prefab object.
        json lone = json::parse(R"({"name": "Bullet", "components": []})");
        CHECK(testName, SceneFormat::Migrate(lone, error) && lone["entities"].size() == 1);

        // Current version passes through unchanged.
        json current = SceneFormat::Wrap(json::array());
        const json before = current;
        CHECK(testName, SceneFormat::Migrate(current, error) && current == before);

        // Newer files and garbage are refused, and left untouched.
        json newer = json{{"format", SceneFormat::kFormatName}, {"version", SceneFormat::kCurrentVersion + 1}, {"entities", json::array()}};
        const json newerBefore = newer;
        CHECK(testName, !SceneFormat::Migrate(newer, error) && !error.empty() && newer == newerBefore);
        json garbage = json(42);
        CHECK(testName, !SceneFormat::Migrate(garbage, error));
        json otherFormat = json{{"format", "SomethingElse"}, {"version", 2}};
        CHECK(testName, !SceneFormat::Migrate(otherFormat, error));
    }

    void ExportSafetyRefusesEngineAndProjectFolders()
    {
        const char* testName = "Export.RefusesEngineAndProjectFolders";
        namespace fs = std::filesystem;

        const fs::path base = fs::temp_directory_path() / "kitsomo_export_safety_test";
        fs::remove_all(base);
        const fs::path engine = base / "Engine";
        const fs::path project = engine / "Projects" / "Game";
        fs::create_directories(engine / "build" / "Debug");
        fs::create_directories(project / "Assets");
        std::string reason;

        // The bug: "Build" resolved to the engine's build folder (Windows is case-insensitive).
        CHECK(testName, !ExportSafety::CheckLocation(engine / "Build", engine, project, reason));
        CHECK(testName, !ExportSafety::CheckLocation(engine / "build" / "Debug", engine, project, reason));
        CHECK(testName, !ExportSafety::CheckLocation(engine, engine, project, reason));
        CHECK(testName, !ExportSafety::CheckLocation(base, engine, project, reason)); // contains the engine
        CHECK(testName, !ExportSafety::CheckLocation(project, engine, project, reason));
        CHECK(testName, !ExportSafety::CheckLocation(project / "Assets" / "Out", engine, project, reason));
        CHECK(testName, !ExportSafety::CheckLocation("", engine, project, reason));

        CHECK(testName, ExportSafety::CheckLocation(project / "Export", engine, project, reason));
        CHECK(testName, ExportSafety::CheckLocation(engine / "Export", engine, project, reason));
        CHECK(testName, ExportSafety::CheckLocation(base / "Elsewhere" / "Game", engine, project, reason));

        fs::remove_all(base);
    }

    void ExportSafetyOnlyClearsExportFolders()
    {
        const char* testName = "Export.OnlyClearsExportFolders";
        namespace fs = std::filesystem;

        const fs::path base = fs::temp_directory_path() / "kitsomo_export_clear_test";
        fs::remove_all(base);
        std::string reason;

        CHECK(testName, ExportSafety::CanClear(base / "missing", reason));

        fs::create_directories(base / "empty");
        CHECK(testName, ExportSafety::CanClear(base / "empty", reason));

        fs::create_directories(base / "someones_files");
        std::ofstream(base / "someones_files" / "notes.txt") << "important";
        CHECK(testName, !ExportSafety::CanClear(base / "someones_files", reason));

        fs::create_directories(base / "export");
        ExportSafety::WriteMarker(base / "export");
        std::ofstream(base / "export" / "Game.exe") << "x";
        CHECK(testName, ExportSafety::CanClear(base / "export", reason));

        // Exports made before the marker existed.
        fs::create_directories(base / "old_export" / "Generated");
        std::ofstream(base / "old_export" / "Generated" / "RuntimeMain.cpp") << "int main() {}";
        CHECK(testName, ExportSafety::CanClear(base / "old_export", reason));

        std::ofstream(base / "a_file") << "x";
        CHECK(testName, !ExportSafety::CanClear(base / "a_file", reason));

        fs::remove_all(base);
    }

    void AssetPathsAreStoredRelativeToTheProject()
    {
        const char* testName = "Assets.PathsAreStoredRelativeToTheProject";
        namespace fs = std::filesystem;

        const fs::path base = fs::temp_directory_path() / "kitsomo_asset_path_test";
        fs::remove_all(base);
        const fs::path project = base / "My Game";
        fs::create_directories(project / "Assets" / "Textures");
        std::ofstream(project / "Assets" / "Textures" / "a.png") << "x";

        AssetReference::SetProjectRoot(project);

        // Inside the project -> relative, forward slashes.
        CHECK(testName, AssetReference::ToStoredPath((project / "Assets" / "Textures" / "a.png").string()) == "Assets/Textures/a.png");
        CHECK(testName, AssetReference::ToStoredPath("Assets\\Textures\\a.png") == "Assets/Textures/a.png");
        CHECK(testName, AssetReference::ToStoredPath("") == "");

        // Saved on another PC / before the project moved -> cut at "Assets".
        CHECK(testName, AssetReference::ToStoredPath("C:\\Users\\someone\\Projects\\My Game\\Assets\\Textures\\a.png") ==
                            "Assets/Textures/a.png");
        // A folder named Assets above the project: the one that exists wins.
        CHECK(testName, AssetReference::ToStoredPath("D:\\Assets\\Games\\My Game\\Assets\\Textures\\a.png") ==
                            "Assets/Textures/a.png");
        // Nothing to make portable: unchanged.
        CHECK(testName, AssetReference::ToStoredPath("D:\\Elsewhere\\b.png") == fs::path("D:\\Elsewhere\\b.png").lexically_normal().string());

        // Relative paths resolve against the project, not the working directory.
        TestAssetReference asset;
        asset.SetPath((project / "Assets" / "Textures" / "a.png").string());
        CHECK(testName, asset.GetPath() == "Assets/Textures/a.png");
        CHECK(testName, asset.Resolve(asset.GetPath()) == project.lexically_normal() / "Assets/Textures/a.png");

        AssetReference::SetProjectRoot({});
        fs::remove_all(base);
    }

    struct HandleTestComponent : public Component
    {
    };
    struct OtherHandleTestComponent : public Component
    {
        int value = 7;
    };

    void HandlesReadNullOnceTheObjectIsDestroyed()
    {
        const char* testName = "Handle.ReadsNullOnceTheObjectIsDestroyed";

        Handle<HandleTestComponent> empty;
        CHECK(testName, !empty && empty.Get() == nullptr && !empty.IsDestroyed());

        auto object = std::make_unique<HandleTestComponent>();
        Handle<HandleTestComponent> handle = object.get();
        const Handle<HandleTestComponent> copy = handle;
        CHECK(testName, handle && handle.Get() == object.get() && copy == handle);

        object.reset();
        CHECK(testName, !handle && handle.Get() == nullptr && handle.IsDestroyed());
        CHECK(testName, copy.Get() == nullptr);

        // New objects never revive an old handle, even at the same address
        // (instance IDs are never reused).
        std::vector<std::unique_ptr<HandleTestComponent>> fresh;
        for (int i = 0; i < 64; ++i)
            fresh.push_back(std::make_unique<HandleTestComponent>());
        CHECK(testName, handle.Get() == nullptr);

        // A copied component is a different object with its own identity.
        OtherHandleTestComponent original;
        OtherHandleTestComponent duplicate(original);
        CHECK(testName, duplicate.GetInstanceID() != original.GetInstanceID());
        Handle<OtherHandleTestComponent> toOriginal = &original;
        duplicate = original; // assignment keeps the target's identity
        CHECK(testName, toOriginal.Get() == &original && toOriginal->value == 7);

        handle = fresh[0].get();
        CHECK(testName, handle.Get() == fresh[0].get());
        handle = nullptr;
        CHECK(testName, !handle && !handle.IsDestroyed());
    }

    struct TestCase
    {
        const char* name;
        void (*run)();
    };

    const TestCase testCases[] = {
        {"Registry.RegistersAndFindsAName", RegistersAndFindsAName},
        {"Registry.UnknownNamesAreInvalid", UnknownNamesAreInvalid},
        {"Registry.AssociatesAndUnregistersTypes", AssociatesAndUnregistersTypes},
        {"Vector.ArithmeticAndComparison", Vector2ArithmeticAndComparison},
        {"Vector.MathProducesExpectedResults", VectorMathProducesExpectedResults},
        {"Vector.Vector3AndVector4SupportCoreOperations", Vector3AndVector4SupportCoreOperations},
        {"Guid.GenerationUsesRfc4122VersionFourFormat", GuidGenerationUsesRfc4122VersionFourFormat},
        {"CommandHistory.ExecutesUndoesAndRedoes", CommandHistoryExecutesUndoesAndRedoes},
        {"Registry.StopsAtItsCapacity", ComponentRegistryStopsAtItsCapacity},
        {"Events.DispatchesAndUnsubscribesSafely", EventSystemDispatchesAndUnsubscribesSafely},
        {"Events.KeepsEventChannelsIndependent", EventSystemKeepsEventChannelsIndependent},
        {"Serialization.PreservesEntityAndComponentData", SerializationPreservesEntityAndComponentData},
        {"Logger.DeliversLevelAndMessageToCallback", LoggerDeliversLevelAndMessageToCallback},
        {"Clipboard.CopiesAndClearsSerializedEntities", ClipboardCopiesAndClearsSerializedEntities},
        {"Systems.UpdatesRegisteredSystems", SystemsUpdateRegisteredSystems},
        {"Assets.MaintainsReferenceLifecycleAndPaths", AssetsMaintainReferenceLifecycleAndPaths},
        {"Registry.TypeNameUsesRegisteredNameOrStripsPrefix", TypeNameUsesRegisteredNameOrStripsPrefix},
        {"Registry.ProjectTypesAreDroppedButIdsAreKept", ProjectTypesAreDroppedButIdsAreKept},
        {"Prefab.InstancesGetUniqueGuidsAndInternalRefs", PrefabInstancesGetUniqueGuids},
        {"Timestep.RunsStepsIndependentOfFrameRate", FixedTimestepRunsStepsIndependentOfFrameRate},
        {"Timestep.CapsStepsAndDropsBacklog", FixedTimestepCapsStepsAndDropsBacklog},
        {"Broadphase.FindsOverlapsOnceAndSkipsFarBoxes", BroadphaseFindsOverlapsOnce},
        {"Broadphase.MatchesBruteForceIncludingLargeAndInvalidBoxes", BroadphaseMatchesBruteForce},
        {"Fields.TypedRoundTripAndLegacyStrings", FieldsTypedRoundTripAndLegacyStrings},
        {"Fields.RejectMismatchAndKeepValue", FieldsRejectMismatchAndKeepValue},
        {"SceneFormat.MigratesOldAndRejectsNewer", SceneFormatMigratesOldAndRejectsNewer},
        {"Export.RefusesEngineAndProjectFolders", ExportSafetyRefusesEngineAndProjectFolders},
        {"Export.OnlyClearsExportFolders", ExportSafetyOnlyClearsExportFolders},
        {"Handle.ReadsNullOnceTheObjectIsDestroyed", HandlesReadNullOnceTheObjectIsDestroyed},
        {"Assets.PathsAreStoredRelativeToTheProject", AssetPathsAreStoredRelativeToTheProject},
    };

    bool RunTest(const TestCase& testCase)
    {
        const int failuresBefore = failures;
        testCase.run();

        if (failures == failuresBefore)
        {
            std::cout << "PASSED: " << testCase.name << '\n';
            return true;
        }

        return false;
    }
}

int main(int argc, char* argv[])
{
    if (argc == 2)
    {
        for (const auto& testCase : testCases)
        {
            if (std::strcmp(argv[1], testCase.name) == 0)
            {
                return RunTest(testCase) ? 0 : 1;
            }
        }

        std::cerr << "Unknown test: " << argv[1] << '\n';
        return 2;
    }

    for (const auto& testCase : testCases)
    {
        RunTest(testCase);
    }

    if (failures == 0)
    {
        std::cout << "All unit tests passed.\n";
        return 0;
    }

    std::cerr << failures << " test assertion(s) failed.\n";
    return 1;
}