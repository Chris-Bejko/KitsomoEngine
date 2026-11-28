#include "EntityRefField.h"

#include "Entity.h"
#include "ReferenceLookup.h"

SerializedField::json EntityRefField::Serialize() const
{
    // Keep an unresolved GUID rather than dropping the reference.
    Entity *entity = get();
    const std::string current = entity ? entity->GetGUID() : guid;
    return current.empty() ? json(nullptr) : json(current);
}

bool EntityRefField::Deserialize(const json &input)
{
    std::string parsed;
    if (!ReferenceLookup::ParseEntityRef(input, parsed))
        return RejectValue(input, "an entity GUID or null");

    guid = parsed;
    set(nullptr);
    return true;
}

void EntityRefField::Resolve()
{
    set(ReferenceLookup::FindEntity(guid));
}

void EntityRefField::Set(Entity *entity)
{
    set(entity);
    guid = entity ? entity->GetGUID() : "";
}

void EntityRefField::Refresh()
{
    Entity *current = get();
    if (current && !ReferenceLookup::IsLive(current))
    {
        set(nullptr);
        current = nullptr;
    }

    if (current)
        guid = current->GetGUID();
    else if (!guid.empty())
        Resolve();
}
