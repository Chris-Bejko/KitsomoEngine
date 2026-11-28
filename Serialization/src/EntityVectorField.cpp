#include "EntityVectorField.h"

#include <sstream>

#include "Entity.h"
#include "ReferenceLookup.h"

SerializedField::json EntityVectorField::Serialize() const
{
    json out = json::array();
    for (size_t i = 0; i < ElementCount(); ++i)
    {
        Entity *entity = ElementAt(i);
        // Keep an unresolved (or destroyed) entry's GUID rather than dropping it.
        const std::string guid = entity ? entity->GetGUID() : (i < guids.size() ? guids[i] : "");
        out.push_back(guid.empty() ? json(nullptr) : json(guid));
    }
    return out;
}

bool EntityVectorField::Deserialize(const json &input)
{
    std::vector<std::string> parsed;

    if (input.is_array())
    {
        for (const json &element : input)
        {
            std::string guid;
            if (!ReferenceLookup::ParseEntityRef(element, guid))
                return RejectValue(input, "an array of entity GUIDs");
            parsed.push_back(guid);
        }
    }
    else if (input.is_string())
    {
        // Legacy v1: "guid;guid;guid"
        std::stringstream ss(input.get<std::string>());
        std::string token;
        while (std::getline(ss, token, ';'))
            parsed.push_back(token == "null" ? "" : token);
    }
    else if (!input.is_null())
    {
        return RejectValue(input, "an array of entity GUIDs");
    }

    guids = std::move(parsed);
    ResizeElements(0);
    ResizeElements(guids.size());
    return true;
}

void EntityVectorField::Resolve()
{
    std::vector<Entity *> resolved;
    std::vector<std::string> kept;

    for (const std::string &guid : guids)
    {
        if (Entity *entity = ReferenceLookup::FindEntity(guid))
        {
            resolved.push_back(entity);
            kept.push_back(guid);
        }
    }

    ResizeElements(0);
    ResizeElements(resolved.size());
    for (size_t i = 0; i < resolved.size(); ++i)
        SetElement(i, resolved[i]);
    guids = std::move(kept);
}

void EntityVectorField::SyncSize()
{
    guids.resize(ElementCount());
}

void EntityVectorField::Set(size_t i, Entity *entity)
{
    SyncSize();
    if (i >= ElementCount())
        return;
    SetElement(i, entity);
    guids[i] = entity ? entity->GetGUID() : "";
}

void EntityVectorField::Add()
{
    ResizeElements(ElementCount() + 1);
    SyncSize();
}

void EntityVectorField::Remove(size_t i)
{
    SyncSize();
    if (i >= ElementCount())
        return;
    EraseElement(i);
    guids.erase(guids.begin() + static_cast<std::ptrdiff_t>(i));
}

void EntityVectorField::Refresh()
{
    SyncSize();
    for (size_t i = 0; i < ElementCount(); ++i)
    {
        Entity *entity = ElementAt(i);
        if (entity && !ReferenceLookup::IsLive(entity))
        {
            SetElement(i, nullptr);
            entity = nullptr;
        }

        if (entity)
            guids[i] = entity->GetGUID();
        else if (!guids[i].empty())
            SetElement(i, ReferenceLookup::FindEntity(guids[i]));
    }
}
