#pragma once
#include "Command.h"
#include "Entity.h"
#include "Engine.h"
#include "Vector2.h"
#include "Transform.h"
#include "ComponentRegistry.h"
#include "GUIDRemap.h"
class DuplicateEntityCommand : public Command
{
public:
    DuplicateEntityCommand(Entity *original, float offsetX = 10.0f, float offsetY = 0.0f)
        : originalEntity(original), offset(offsetX, offsetY), duplicatedEntity(nullptr)
    {
    }

    void Execute() override
    {
        if (!originalEntity)
            return;

        std::string newName = Engine::get().GetManager()->GetUniqueName(originalEntity->GetName());
        // Same data Save() writes (Transform included, so rotation/scale are
        // kept), with fresh GUIDs and self-references rewritten.
        std::vector<SerializedEntity> copy(1, SerializedEntity(originalEntity->GetName(), originalEntity->GetGUID()));
        copy[0].GetComponents() = originalEntity->GetSerializedComponents();
        RemapGUIDs(copy);

        duplicatedEntity = new Entity(newName, copy[0].GetGUID());

        for (const auto &serialized : copy[0].GetComponents())
        {
            auto it = ComponentRegistry::get().GetAll().find(serialized.GetType());
            if (it != ComponentRegistry::get().GetAll().end())
                it->second.factory(duplicatedEntity, serialized);
        }

        auto mousePixel = sf::Mouse::getPosition(Engine::get().GetWindow());
        auto mouseWorld = Engine::get().GetWindow().mapPixelToCoords(mousePixel);

        if (duplicatedEntity->HasComponent<Transform>())
            duplicatedEntity->GetComponent<Transform>().position = Vector2F(mouseWorld.x, mouseWorld.y);

        Engine::get().GetManager()->ClearInspector();
        Engine::get().Spawn(duplicatedEntity);
        Engine::get().GetManager()->SetSelectedEntity(duplicatedEntity);
    }

    void Undo() override
    {
        if (duplicatedEntity)
        {
            duplicatedEntity->Destroy();
            duplicatedEntity = nullptr;
            Engine::get().GetManager()->SetSelectedEntity(originalEntity);
        }
    }

    std::string GetDescription() const override
    {
        return "Duplicate Entity: " + originalEntity->GetName();
    }

private:
    Entity *originalEntity;
    Entity *duplicatedEntity;
    Vector2F offset;
};
