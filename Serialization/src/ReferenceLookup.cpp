#include "ReferenceLookup.h"

#include "Engine.h"
#include "Entity.h"

namespace
{
    template <typename Fn>
    bool ForEachSceneEntity(Fn &&fn)
    {
        EntityManager *manager = Engine::get().GetManager();
        if (!manager)
            return false;

        for (auto &entity : manager->GetEntities())
            if (entity && fn(entity.get()))
                return true;
        for (auto &entity : manager->GetUnvalidatedEntities())
            if (entity && fn(entity.get()))
                return true;
        return false;
    }

    template <typename Fn>
    bool ForEachComponentOf(Entity *entity, Fn &&fn)
    {
        for (auto &component : entity->GetComponents())
            if (component && fn(component.get()))
                return true;
        for (auto &component : entity->GetUnvalidatedComponents())
            if (component && fn(component.get()))
                return true;
        return false;
    }

    bool IsEmptyRef(const nlohmann::json &value)
    {
        return value.is_null() || (value.is_string() && (value.get<std::string>().empty() || value.get<std::string>() == "null"));
    }
}

namespace ReferenceLookup
{
    Entity *FindEntity(const std::string &entityGUID)
    {
        if (entityGUID.empty())
            return nullptr;

        Entity *found = nullptr;
        ForEachSceneEntity([&](Entity *e) {
            if (e->GetGUID() != entityGUID)
                return false;
            found = e;
            return true;
        });
        return found;
    }

    Component *FindComponent(const std::string &entityGUID, const std::string &componentGUID)
    {
        Entity *entity = FindEntity(entityGUID);
        if (!entity || componentGUID.empty())
            return nullptr;

        Component *found = nullptr;
        ForEachComponentOf(entity, [&](Component *c) {
            if (c->GetGUID() != componentGUID)
                return false;
            found = c;
            return true;
        });
        return found;
    }

    bool IsLive(const Entity *entity)
    {
        if (!entity)
            return false;
        return ForEachSceneEntity([&](Entity *e) { return e == entity; });
    }

    bool IsLive(const Component *component)
    {
        if (!component)
            return false;
        return ForEachSceneEntity([&](Entity *e) {
            return ForEachComponentOf(e, [&](Component *c) { return c == component; });
        });
    }

    nlohmann::json ComponentRefToJson(const std::string &entityGUID, const std::string &componentGUID)
    {
        if (entityGUID.empty() || componentGUID.empty())
            return nullptr;
        return {{"entity", entityGUID}, {"component", componentGUID}};
    }

    bool ParseComponentRef(const nlohmann::json &value, std::string &entityGUID, std::string &componentGUID)
    {
        if (IsEmptyRef(value))
        {
            entityGUID.clear();
            componentGUID.clear();
            return true;
        }

        if (value.is_object())
        {
            auto entity = value.find("entity");
            auto component = value.find("component");
            if (entity == value.end() || component == value.end() || !entity->is_string() || !component->is_string())
                return false;
            entityGUID = entity->get<std::string>();
            componentGUID = component->get<std::string>();
            return true;
        }

        if (value.is_string())
        {
            // Legacy v1: "entityGUID|componentGUID"
            const std::string packed = value.get<std::string>();
            const auto pipe = packed.find('|');
            if (pipe == std::string::npos || pipe == 0 || pipe + 1 >= packed.size())
                return false;
            entityGUID = packed.substr(0, pipe);
            componentGUID = packed.substr(pipe + 1);
            return true;
        }

        return false;
    }

    bool ParseEntityRef(const nlohmann::json &value, std::string &entityGUID)
    {
        if (IsEmptyRef(value))
        {
            entityGUID.clear();
            return true;
        }
        if (!value.is_string())
            return false;
        entityGUID = value.get<std::string>();
        return true;
    }
}
