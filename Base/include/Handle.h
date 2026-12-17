#pragma once

#include <cstddef>
#include <type_traits>
#include <typeinfo>

#include "ObjectRegistry.h"

class Entity;
class Component;

// A safe reference to an Entity or a Component (Handle<Entity>, Handle<Sprite>,
// Handle<GameManager>, ...). Use it instead of a raw pointer whenever you keep a
// reference to something on ANOTHER entity, which can be destroyed while you
// still hold it:
//
//     Handle<GameManager> gameManager;            // Field("gameManager", gameManager);
//     gameManager = FindObjectOfType<GameManager>();
//
//     if (GameManager *gm = gameManager.Get())     // nullptr once it is destroyed
//         gm->AddToScore(1);
//     if (gameManager)                             // or test it
//         gameManager->AddToScore(1);              // -> aborts with a clear error if dead
//
// It stores the object's instance ID (never reused), not its address, so a
// destroyed object reads back as nullptr instead of dangling. Get() is one
// hash lookup. Raw pointers to your OWN entity's components (sprite, rigidbody)
// are fine: they live exactly as long as you do.
//
// A handle becomes empty when its object is deleted (at the end of the frame
// it was Destroy()ed in), not at the Destroy() call; check
// entity->IsPendingDestroy() if that matters.
template <typename T>
class Handle
{
    // disjunction short-circuits, so Handle<Entity> works where Entity is
    // only forward-declared (is_base_of needs a complete type).
    static_assert(std::disjunction_v<std::is_same<T, Entity>, std::is_base_of<Component, T>>,
                  "Handle<T>: T must be Entity or a Component type");

public:
    Handle() = default;
    Handle(std::nullptr_t) {}
    Handle(T *object) : id(IdOf(object)) {}

    Handle &operator=(T *object)
    {
        id = IdOf(object);
        return *this;
    }
    Handle &operator=(std::nullptr_t)
    {
        id = kNoInstance;
        return *this;
    }

    // The object, or nullptr if it was destroyed or the handle is empty.
    T *Get() const
    {
        if constexpr (std::is_same_v<T, Entity>)
            return ObjectRegistry::FindEntity(id);
        else
            // The ID was taken from a T (IDs are never reused), so the object
            // behind it is a T.
            return static_cast<T *>(ObjectRegistry::FindComponent(id));
    }

    explicit operator bool() const { return Get() != nullptr; }

    // Aborts with a clear error if the object is gone (see the class comment).
    T *operator->() const
    {
        T *object = Get();
        if (!object)
            ObjectRegistry::DeadHandle(TypeLabel());
        return object;
    }
    T &operator*() const { return *operator->(); }

    void Reset() { id = kNoInstance; }

    // The handle was set and its object no longer exists.
    bool IsDestroyed() const { return id != kNoInstance && Get() == nullptr; }

    InstanceID GetInstanceID() const { return id; }

    friend bool operator==(const Handle &a, const Handle &b) { return a.id == b.id; }
    friend bool operator!=(const Handle &a, const Handle &b) { return a.id != b.id; }

private:
    static InstanceID IdOf(T *object) { return object ? object->GetInstanceID() : kNoInstance; }
    static const char *TypeLabel()
    {
        if constexpr (std::is_same_v<T, Entity>)
            return "Entity";
        else
            return typeid(T).name();
    }

    InstanceID id = kNoInstance;
};

// The object behind a raw pointer or a handle (nullptr if empty/destroyed).
// Lets code that stores references (the list fields) treat both alike.
template <typename T>
T *RawPointer(T *pointer) { return pointer; }
template <typename T>
T *RawPointer(const Handle<T> &handle) { return handle.Get(); }
