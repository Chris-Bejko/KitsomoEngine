#include "IntegrationTest.h"

#include "Component.h"
#include "ComponentTypeRegistry.h"
#include "Entity.h"
#include "EntityManager.h"
#include "Serialization.h"
#include "SerializedComponent.h"
#include "Transform.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <iostream>
#include <string>

using IntegrationTest::NearlyEqual;

namespace
{
    struct LifecycleCounters
    {
        int initialized = 0;
        int awakened = 0;
        int updated = 0;
        int engineUpdated = 0;
    };

    class LifecycleComponent final : public Component
    {
    public:
        explicit LifecycleComponent(LifecycleCounters& counters)
            : counters(counters)
        {
        }

        bool Init() override
        {
            ++counters.initialized;
            return true;
        }

        void Awake() override
        {
            ++counters.awakened;
        }

        void update(float) override
        {
            ++counters.updated;
        }

        void updateEngine(float) override
        {
            ++counters.engineUpdated;
        }

    private:
        LifecycleCounters& counters;
    };

}

INTEGRATION_TEST(EntityManagerLifecycle)
    {
        EntityManager manager;

        auto* firstEntity = new Entity("Enemy", "integration-enemy-1");
        auto* secondEntity = new Entity("Enemy", "integration-enemy-2");

        manager.addEntity(firstEntity);
        manager.addEntity(secondEntity);

        CHECK(manager.GetTotalEntities() == 0);
        CHECK(manager.GetUnvalidatedEntities().size() == 2);

        manager.ValidateAdded();

        CHECK(manager.GetTotalEntities() == 2);
        CHECK(manager.GetUnvalidatedEntities().empty());
        CHECK(firstEntity->GetName() == "Enemy");
        CHECK(secondEntity->GetName() == "Enemy (1)");
        CHECK(manager.GetUniqueName("Enemy") == "Enemy (2)");
        CHECK(manager.GetUniqueName("Enemy (1)") == "Enemy (2)");

        manager.ClearAllEntities();
        CHECK(manager.GetTotalEntities() == 0);
        CHECK(manager.GetUnvalidatedEntities().empty());
    }

INTEGRATION_TEST(EntityHierarchyAndTransforms)
    {
        Entity parent("Parent", "integration-parent");
        Entity child("Child", "integration-child");
        Entity secondParent("Second Parent", "integration-second-parent");

        parent.transform->position = Vector2F(10.0f, 20.0f);
        parent.transform->scale = Vector2F(2.0f, 3.0f);
        parent.transform->rotation = 90.0f;
        child.transform->position = Vector2F(4.0f, 0.0f);
        child.transform->scale = Vector2F(0.5f, 2.0f);
        child.transform->rotation = 15.0f;

        child.SetParent(&parent);
        const Vector2F worldPosition = child.transform->GetWorldPosition();
        const Vector2F worldScale = child.transform->GetWorldScale();

        CHECK(child.GetParent() == &parent);
        CHECK(parent.GetChildren().size() == 1);
        CHECK(parent.GetChildren().front() == &child);
        CHECK(child.transform->GetParent() == parent.transform);
        CHECK(NearlyEqual(worldPosition.x, 10.0f));
        CHECK(NearlyEqual(worldPosition.y, 28.0f));
        CHECK(worldScale == Vector2F(1.0f, 6.0f));
        CHECK(NearlyEqual(child.transform->GetWorldRotation(), 105.0f));

        child.SetParent(&secondParent);
        CHECK(child.GetParent() == &secondParent);
        CHECK(parent.GetChildren().empty());
        CHECK(secondParent.GetChildren().size() == 1);

        child.SetParent(nullptr);
        CHECK(!child.HasParent());
        CHECK(secondParent.GetChildren().empty());
        CHECK(child.transform->GetParent() == nullptr);
    }

INTEGRATION_TEST(EntityActiveHierarchy)
    {
        Entity parent("Parent", "active-parent");
        Entity child("Child", "active-child");
        child.SetParent(&parent);

        CHECK(parent.IsActiveInHierarchy());
        CHECK(child.IsActiveInHierarchy());

        parent.SetActive(false);
        CHECK(!parent.IsActiveInHierarchy());
        CHECK(!child.IsActiveInHierarchy());

        parent.SetActive(true);
        child.SetActive(false);
        CHECK(parent.IsActiveInHierarchy());
        CHECK(!child.IsActiveInHierarchy());

        child.SetActive(true);
        child.SetPendingDestroy(true);
        CHECK(!child.IsActiveInHierarchy());
    }

INTEGRATION_TEST(EntityManagerRemovesPendingEntities)
    {
        EntityManager manager;
        auto* firstEntity = new Entity("First", "remove-first");
        auto* secondEntity = new Entity("Second", "remove-second");
        manager.addEntity(firstEntity);
        manager.addEntity(secondEntity);
        manager.ValidateAdded();

        secondEntity->SetPendingDestroy(true);
        manager.ValidateRemoved();

        CHECK(manager.GetTotalEntities() == 1);
        CHECK(manager.GetEntities().front().get() == firstEntity);

        manager.RemoveEntityByGUID("remove-first");
        CHECK(manager.GetTotalEntities() == 0);
    }

INTEGRATION_TEST(EntitySerializesComponentFields)
    {
        Entity entity("Serializable", "serialize-entity");
        entity.transform->position = Vector2F(12.5f, -4.0f);
        entity.transform->scale = Vector2F(2.0f, 3.0f);
        entity.transform->rotation = 45.0f;
        entity.ValidateAddedComponents();

        const auto components = entity.GetSerializedComponents();
        const auto transformIt = std::find_if(
            components.begin(),
            components.end(),
            [](const SerializedComponent& component)
            {
                return component.GetFields().count("position.x") > 0;
            });

        CHECK(transformIt != components.end());
        if (transformIt == components.end())
            return;

        // Fields are typed JSON values (numbers, not "12.500000" strings).
        const auto& fields = transformIt->GetFields();
        auto number = [&](const char* name) {
            const auto it = fields.find(name);
            return it != fields.end() && it->second.is_number() ? it->second.get<float>() : -999.0f;
        };
        CHECK(NearlyEqual(number("position.x"), 12.5f));
        CHECK(NearlyEqual(number("position.y"), -4.0f));
        CHECK(NearlyEqual(number("rotation"), 45.0f));
        CHECK(NearlyEqual(number("scale.x"), 2.0f));
        CHECK(NearlyEqual(number("scale.y"), 3.0f));
    }

INTEGRATION_TEST(EntityComponentLifecycle)
    {
        const ComponentID componentID =
            ComponentTypeRegistry::get().RegisterType<LifecycleComponent>("IntegrationLifecycleComponent");
        CHECK(componentID != INVALID_COMPONENT_ID);

        LifecycleCounters counters;
        EntityManager manager;
        auto* entity = new Entity("Lifecycle", "lifecycle-entity");
        auto* component = entity->AddComponent<LifecycleComponent>(counters);
        CHECK(component != nullptr);
        if (component == nullptr)
            return;

        CHECK(component->entity == entity);
        CHECK(counters.initialized == 1);
        CHECK(entity->HasComponent<LifecycleComponent>());
        // Pending until the entity is validated: its Transform and this one.
        CHECK(entity->GetUnvalidatedComponents().size() == 2);

        manager.addEntity(entity);
        manager.Awake();
        CHECK(counters.awakened == 1);

        manager.update(0.016f);
        CHECK(counters.updated == 1);

        entity->SetActive(false);
        manager.update(0.016f);
        CHECK(counters.updated == 1);

        entity->RemoveComponent(component);
        CHECK(!entity->HasComponent<LifecycleComponent>());
        CHECK(entity->GetComponentOfType<LifecycleComponent>() == nullptr);
    }

INTEGRATION_TEST(EntityManagerClearsInspectorState)
    {
        EntityManager manager;
        auto* firstEntity = new Entity("First", "inspector-first");
        auto* secondEntity = new Entity("Second", "inspector-second");
        manager.addEntity(firstEntity);
        manager.addEntity(secondEntity);
        manager.ValidateAdded();

        firstEntity->displayComponents = true;
        secondEntity->displayComponents = true;
        manager.ClearInspector();

        CHECK(!firstEntity->displayComponents);
        CHECK(!secondEntity->displayComponents);
    }

INTEGRATION_TEST(EntityManagerSerializesEntitySet)
    {
        EntityManager manager;
        auto* firstEntity = new Entity("Serialize First", "serialize-first");
        auto* secondEntity = new Entity("Serialize Second", "serialize-second");
        firstEntity->transform->position = Vector2F(8.0f, 9.0f);
        firstEntity->ValidateAddedComponents();
        secondEntity->ValidateAddedComponents();
        manager.addEntity(firstEntity);
        manager.addEntity(secondEntity);
        manager.ValidateAdded();

        const auto serialized = manager.SerializeEntities();

        CHECK(serialized.size() == 2);
        // Spawn order (it is the order in the scene file, and the draw order
        // within a layer).
        CHECK(serialized.at(0).entityName == "Serialize First");
        CHECK(serialized.at(1).entityName == "Serialize Second");
        CHECK(!serialized.at(0).components.empty());
        CHECK(!serialized.at(1).components.empty());
    }
