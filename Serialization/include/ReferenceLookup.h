#pragma once

#include <string>

#include "nlohmann/json.hpp"

class Entity;
class Component;

// GUID lookups shared by the reference fields. Search the scene, including
// entities/components that were added this frame and are not validated yet.
namespace ReferenceLookup
{
    Entity *FindEntity(const std::string &entityGUID);
    Component *FindComponent(const std::string &entityGUID, const std::string &componentGUID);

    // True if the pointer is a live entity/component in the scene. The editor
    // uses this before touching a stored pointer, which may point at
    // something destroyed since (e.g. during play mode).
    bool IsLive(const Entity *entity);
    bool IsLive(const Component *component);

    // A component reference as JSON: {"entity": "...", "component": "..."},
    // or null when empty.
    nlohmann::json ComponentRefToJson(const std::string &entityGUID, const std::string &componentGUID);

    // Accepts the object form, the legacy v1 "entityGUID|componentGUID"
    // string, and null / "" / "null" (empty reference). False if malformed.
    bool ParseComponentRef(const nlohmann::json &value, std::string &entityGUID, std::string &componentGUID);

    // Accepts a GUID string or null / "" / "null" (empty). False otherwise.
    bool ParseEntityRef(const nlohmann::json &value, std::string &entityGUID);
}
