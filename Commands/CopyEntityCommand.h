#pragma once
#include "ComponentTypeRegistry.h"
#include "Command.h"
#include "EntityClipboard.h"
#include "Entity.h"
#include <regex>
class CopyEntityCommand : public Command
{
public:
    CopyEntityCommand(Entity *entity) : entityToCopy(entity)
    {
    }

    void Execute() override
    {
        if (!entityToCopy)
            return;

        SerializedEntityClipboard clipboard;
        clipboard.name = entityToCopy->GetName();
        clipboard.guid = entityToCopy->GetGUID();
        clipboard.components = entityToCopy->GetSerializedComponents();

        EntityClipboard::get().Copy(clipboard);
    }
    void Undo() override
    {
        EntityClipboard::get().Clear();
    }

    std::string GetDescription() const override
    {
        return "Copy Entity: " + entityToCopy->GetName();
    }

private:
    Entity *entityToCopy;
};
