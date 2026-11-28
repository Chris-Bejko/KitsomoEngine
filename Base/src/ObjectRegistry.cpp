#include "ObjectRegistry.h"

#include <cstdlib>
#include <unordered_map>

#include "Logger.h"

#ifdef _WIN32
#include <Windows.h>
#endif

namespace
{
    struct Registry
    {
        InstanceID nextID = 1; // 0 is kNoInstance
        std::unordered_map<InstanceID, Entity *> entities;
        std::unordered_map<InstanceID, Component *> components;
    };

    // Deliberately leaked: objects may be destroyed during static teardown
    // (after a function-local static would already be gone).
    Registry &Get()
    {
        static Registry *registry = new Registry();
        return *registry;
    }
}

namespace ObjectRegistry
{
    InstanceID Register(Entity *entity)
    {
        Registry &r = Get();
        const InstanceID id = r.nextID++;
        r.entities[id] = entity;
        return id;
    }

    InstanceID Register(Component *component)
    {
        Registry &r = Get();
        const InstanceID id = r.nextID++;
        r.components[id] = component;
        return id;
    }

    void UnregisterEntity(InstanceID id)
    {
        Get().entities.erase(id);
    }

    void UnregisterComponent(InstanceID id)
    {
        Get().components.erase(id);
    }

    Entity *FindEntity(InstanceID id)
    {
        if (id == kNoInstance)
            return nullptr;
        const auto &map = Get().entities;
        const auto it = map.find(id);
        return it == map.end() ? nullptr : it->second;
    }

    Component *FindComponent(InstanceID id)
    {
        if (id == kNoInstance)
            return nullptr;
        const auto &map = Get().components;
        const auto it = map.find(id);
        return it == map.end() ? nullptr : it->second;
    }

    std::size_t EntityCount() { return Get().entities.size(); }
    std::size_t ComponentCount() { return Get().components.size(); }

    void DeadHandle(const char *typeName)
    {
        LOG_ERROR("Handle<", typeName, ">: used with -> but the object was destroyed (or the handle was never set). "
                  "Check `if (handle)` or use handle.Get() when it may be empty.");
#ifdef _WIN32
        if (IsDebuggerPresent())
            __debugbreak();
#endif
        std::abort();
    }
}
