#include "EntityVectorField.h"

#include <sstream>

#include "Entity.h"
#include "ReferenceLookup.h"

SerializedField::json EntityVectorField::Serialize() const
{
    json out = json::array();
    for (size_t i = 0; i < value->size(); ++i)
    {
        Entity *entity = (*value)[i];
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
    value->assign(guids.size(), nullptr);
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

    *value = std::move(resolved);
    guids = std::move(kept);
}

void EntityVectorField::SyncSize()
{
    guids.resize(value->size());
}

void EntityVectorField::Set(size_t i, Entity *entity)
{
    SyncSize();
    if (i >= value->size())
        return;
    (*value)[i] = entity;
    guids[i] = entity ? entity->GetGUID() : "";
}

void EntityVectorField::Add()
{
    value->push_back(nullptr);
    SyncSize();
}

void EntityVectorField::Remove(size_t i)
{
    SyncSize();
    if (i >= value->size())
        return;
    value->erase(value->begin() + static_cast<std::ptrdiff_t>(i));
    guids.erase(guids.begin() + static_cast<std::ptrdiff_t>(i));
}

void EntityVectorField::Refresh()
{
    SyncSize();
    for (size_t i = 0; i < value->size(); ++i)
    {
        Entity *&entity = (*value)[i];
        if (entity && !ReferenceLookup::IsLive(entity))
            entity = nullptr;

        if (entity)
            guids[i] = entity->GetGUID();
        else if (!guids[i].empty())
            entity = ReferenceLookup::FindEntity(guids[i]);
    }
}
