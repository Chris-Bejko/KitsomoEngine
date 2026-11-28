#include "ComponentRefField.h"

#include "Entity.h"
#include "ReferenceLookup.h"

SerializedField::json ComponentRefField::Serialize() const
{
    Component *component = get();
    if (component && component->entity)
        return ReferenceLookup::ComponentRefToJson(component->entity->GetGUID(), component->GetGUID());

    // Keep an unresolved reference rather than dropping it.
    return ReferenceLookup::ComponentRefToJson(entityGUID, componentGUID);
}

bool ComponentRefField::Deserialize(const json &input)
{
    std::string entity, component;
    if (!ReferenceLookup::ParseComponentRef(input, entity, component))
        return RejectValue(input, "{\"entity\": GUID, \"component\": GUID} or null");

    entityGUID = entity;
    componentGUID = component;
    set(nullptr);
    return true;
}

void ComponentRefField::Resolve()
{
    set(ReferenceLookup::FindComponent(entityGUID, componentGUID));
}

bool ComponentRefField::Set(Component *component)
{
    if (!set(component))
        return false;

    if (component && component->entity)
    {
        entityGUID = component->entity->GetGUID();
        componentGUID = component->GetGUID();
    }
    else
    {
        entityGUID.clear();
        componentGUID.clear();
    }
    return true;
}

void ComponentRefField::Refresh()
{
    Component *current = get();
    if (current && !ReferenceLookup::IsLive(current))
    {
        set(nullptr);
        current = nullptr;
    }

    if (current && current->entity)
    {
        entityGUID = current->entity->GetGUID();
        componentGUID = current->GetGUID();
    }
    else if (!componentGUID.empty())
    {
        Resolve();
    }
}
