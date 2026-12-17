#pragma once
#include "ComponentTypeRegistry.h"
#include "Component.h"
#include "Logger.h"
#include "Vector2.h"
#include <functional>
#include <sstream>
#include <regex>
#include "Texture.h"
#include "Audio.h"
#include "MathVectorField.h"
#include "DynamicVectorField.h"
#include "ComponentRefField.h"
#include "ComponentVectorField.h"
#include "Handle.h"

class Engine;

class SerializableScript : public Component
{
    friend class Entity;

public:
    // Primitive fields
    void Field(const char *name, int &val);
    void Field(const char *name, float &val);
    void Field(const char *name, std::string &val);
    void Field(const char *name, bool &val);
    void Field(const char *name, unsigned int &val);
    void Field(const char *name, Entity *&ptr);

    // Safe references (Handle.h): saved exactly like Entity* / T* fields, so a
    // scene keeps working when a member changes from a raw pointer to a Handle.
    void Field(const char *name, Handle<Entity> &handle);

    template <typename T>
    void Field(const char *name, Handle<T> &handle)
    {
        static_assert(std::is_base_of_v<Component, T>, "T must derive from Component");
        Handle<T> *slot = &handle;
        serializedFields.push_back(std::make_unique<ComponentRefField>(
            name,
            [slot]() -> Component * { return slot->Get(); },
            [slot](Component *component) -> bool {
                T *typed = dynamic_cast<T *>(component);
                if (component && !typed)
                    return false;
                *slot = typed;
                return true;
            },
            ComponentTypeName(typeid(T))));
    }

    template <typename T, typename Derived>
    void Field(const char *name, VectorBase<T, Derived> &val)
    {
        serializedFields.push_back(std::make_unique<MathVectorField<T, Derived>>(name, &val));
    }

    void Field(const char *name, AssetReference &asset);
    // Component* field
    template <typename T>
    void Field(const char *name, T *&ptr)
    {
        static_assert(std::is_base_of_v<Component, T>, "T must derive from Component");
        std::string typeName = ComponentTypeName(typeid(T));

        // Typed access: a component of the wrong type is rejected rather than
        // reinterpret_cast into the T* member (which also broke if T was not
        // at offset 0 inside the component).
        T **slot = &ptr;
        serializedFields.push_back(std::make_unique<ComponentRefField>(
            name,
            [slot]() -> Component * { return *slot; },
            [slot](Component *component) -> bool {
                T *typed = dynamic_cast<T *>(component);
                if (component && !typed)
                    return false;
                *slot = typed;
                return true;
            },
            typeName));
    }

    template <typename T>
    void Field(const char *name, std::vector<T> &vec)
    {
        serializedFields.push_back(std::make_unique<DynamicVectorField<T>>(name, &vec));
    }

    // Field for vector of Entity*
    void Field(const char *name, std::vector<Entity *> &vec);

    // Lists of safe references (Handle.h). Saved exactly like the raw-pointer
    // lists. An entry whose object is destroyed during play reads as nullptr
    // (it is not removed, so indices stay stable).
    void Field(const char *name, std::vector<Handle<Entity>> &vec);

    template <typename T>
    void Field(const char *name, std::vector<Handle<T>> &vec)
    {
        static_assert(std::is_base_of_v<Component, T>, "T must derive from Component");
        serializedFields.push_back(
            std::make_unique<ComponentVectorField<T, Handle<T>>>(name, &vec, ComponentTypeName(typeid(T))));
    }

    template <typename T>
    void Field(const char *name, std::vector<T *> &vec)
    {
        static_assert(std::is_base_of_v<Component, T>, "T must derive from Component");

        std::string typeName = ComponentTypeName(typeid(T));

        serializedFields.push_back(std::make_unique<ComponentVectorField<T>>(name, &vec, typeName));
    }

    // EngineT defers the lookup of Engine to instantiation: Engine is only
    // forward-declared here, and GCC/Clang check non-dependent names when the
    // template is defined (MSVC waits until it is used).
    template <typename T, typename EngineT = Engine>
    T *FindObjectOfType()
    {
        for (auto &e : EngineT::get().GetManager()->GetEntities())
        {
            if (e->template HasComponent<T>())
            {
                T *found = &e->template GetComponent<T>();
                return found;
            }
        }
        return nullptr;
    }

    void ResolvePointers() override
    {
        for (auto &field : serializedFields)
        {
            field->Resolve();
        }
    }
    const std::vector<std::unique_ptr<SerializedField>> &GetSerializedFields() const override { return serializedFields; }
    virtual void OnFieldChanged(const std::string &fieldName) {}
    void NotifyFieldChanged(const std::string &fieldName) { OnFieldChanged(fieldName); }
    virtual bool Init() override { return true; }

protected:
    std::vector<std::unique_ptr<SerializedField>> serializedFields;
    bool fieldsRegistered = false;
};