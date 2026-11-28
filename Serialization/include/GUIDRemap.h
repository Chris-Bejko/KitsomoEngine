#pragma once

#include <functional>
#include <string>
#include <unordered_map>
#include <vector>

#include "GUIDGenerator.h"
#include "SerializedComponent.h"
#include "SerializedEntity.h"

// Replaces every old GUID inside every string of a JSON value.
inline void RewriteGUIDs(nlohmann::json &value, const std::unordered_map<std::string, std::string> &mapping)
{
    if (value.is_string())
    {
        std::string text = value.get<std::string>();
        bool changed = false;
        for (const auto &[oldGuid, newGuid] : mapping)
        {
            for (size_t pos = text.find(oldGuid); pos != std::string::npos; pos = text.find(oldGuid, pos + newGuid.size()))
            {
                text.replace(pos, oldGuid.size(), newGuid);
                changed = true;
            }
        }
        if (changed)
            value = text;
    }
    else if (value.is_array() || value.is_object())
    {
        for (auto &child : value)
            RewriteGUIDs(child, mapping);
    }
}

// Gives a set of copied entities (a prefab instance, a paste, a duplicate)
// fresh entity and component GUIDs, and rewrites references *between* them.
//
// Without this every instance of a prefab shares the GUIDs stored in the
// prefab file. Everything that looks entities up by GUID then breaks:
// destroying one bullet removes every bullet, and an instance's component
// references resolve into whichever instance happens to come first.
//
// References live in field values as GUID strings, {"entity", "component"}
// objects, arrays of those, or (legacy v1) "entityGUID|componentGUID" text,
// so every occurrence of an old GUID inside any string in a field's JSON
// value is replaced. References to entities outside
// the copied set (e.g. a scene object) are left untouched, as is a parent
// GUID that points outside the set.
//
// Empty GUIDs stay empty (the spawner generates them). Returns old -> new.
inline std::unordered_map<std::string, std::string> RemapGUIDs(
    std::vector<SerializedEntity> &entities,
    const std::function<std::string()> &generate = [] { return EngineGUID::Generate(); })
{
    std::unordered_map<std::string, std::string> mapping;

    auto remap = [&](const std::string &oldGuid) -> std::string
    {
        if (oldGuid.empty())
            return oldGuid;

        auto [it, inserted] = mapping.try_emplace(oldGuid);
        if (inserted)
            it->second = generate();
        return it->second;
    };

    // Pass 1: assign new GUIDs to everything in the set.
    for (auto &entity : entities)
    {
        entity.SetGUID(remap(entity.GetGUID()));

        for (auto &component : entity.GetComponents())
            component.SetGUID(remap(component.GetGUID()));
    }

    auto lookup = [&](const std::string &oldGuid) -> const std::string *
    {
        auto it = mapping.find(oldGuid);
        return it == mapping.end() ? nullptr : &it->second;
    };

    // Pass 2: rewrite parents and references that point inside the set.
    for (auto &entity : entities)
    {
        if (const std::string *newParent = lookup(entity.GetParentGUID()))
            entity.SetParentGUID(*newParent);

        for (auto &component : entity.GetComponents())
        {
            for (auto &[fieldName, value] : component.GetFields())
                RewriteGUIDs(value, mapping);
        }
    }

    return mapping;
}
