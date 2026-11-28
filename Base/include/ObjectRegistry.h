#pragma once

#include <cstddef>
#include <cstdint>

class Entity;
class Component;

// Every live Entity and Component, by instance ID.
//
// An instance ID is assigned when the object is constructed and is never
// reused (64-bit counter), so an ID that no longer resolves means "that
// object is gone", even if a new object now sits at the same address. Handle<T>
// (Handle.h) is built on this.
//
// Entities and components register themselves in their constructors and
// unregister in their destructors; nothing else needs to call Register.
using InstanceID = std::uint64_t;
constexpr InstanceID kNoInstance = 0;

namespace ObjectRegistry
{
    InstanceID Register(Entity *entity);
    InstanceID Register(Component *component);
    void UnregisterEntity(InstanceID id);
    void UnregisterComponent(InstanceID id);

    // The object, or nullptr if it has been destroyed (or id is kNoInstance).
    Entity *FindEntity(InstanceID id);
    Component *FindComponent(InstanceID id);

    // Number of live objects (for tests and diagnostics).
    std::size_t EntityCount();
    std::size_t ComponentCount();

    // Handle<T>::operator-> on a destroyed / empty handle: logs which type and
    // aborts (breaks into the debugger first), like GetComponent<T>() on a
    // missing component. Use Get() or `if (handle)` when it may be empty.
    [[noreturn]] void DeadHandle(const char *typeName);
}
