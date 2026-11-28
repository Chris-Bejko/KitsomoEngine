#include "EntityRefField.h"

#include "Entity.h"
#include "ReferenceLookup.h"

SerializedField::json EntityRefField::Serialize() const
{
    // Keep an unresolved GUID rather than dropping the reference.
    const std::string current = *value ? (*value)->GetGUID() : guid;
    return current.empty() ? json(nullptr) : json(current);
}

bool EntityRefField::Deserialize(const json &input)
{
    std::string parsed;
    if (!ReferenceLookup::ParseEntityRef(input, parsed))
        return RejectValue(input, "an entity GUID or null");

    guid = parsed;
    *value = nullptr;
    return true;
}

void EntityRefField::Resolve()
{
    *value = ReferenceLookup::FindEntity(guid);
}

void EntityRefField::Set(Entity *entity)
{
    *value = entity;
    guid = entity ? entity->GetGUID() : "";
}

void EntityRefField::Refresh()
{
    if (*value && !ReferenceLookup::IsLive(*value))
        *value = nullptr;

    if (*value)
        guid = (*value)->GetGUID();
    else if (!guid.empty())
        Resolve();
}
