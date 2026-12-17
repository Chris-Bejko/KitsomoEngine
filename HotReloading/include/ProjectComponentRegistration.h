
#pragma once

#include "Entity.h"
#include "ComponentRegistry.h"
#include "SerializableScript.h"

#include <cstddef>
#include <tuple>
#include <utility>

// ============================================================
// Required component checking
// ============================================================

template <typename RequiredTuple, std::size_t... I>
bool ProjectModuleHasRequiredTypesImpl(Entity *entity, std::index_sequence<I...>)
{
    return (entity->HasComponentOfType<std::tuple_element_t<I, RequiredTuple>>() && ...);
}

template <typename T>
bool ProjectModuleHasRequiredTypes(Entity *entity)
{
    using Required = typename ComponentRegistrationMeta<T>::requiredTypes;

    if constexpr (std::tuple_size_v<Required> == 0)
    {
        return true;
    }
    else
    {
        return ProjectModuleHasRequiredTypesImpl<Required>(entity, std::make_index_sequence<std::tuple_size_v<Required>>{});
    }
}

// ============================================================
// Add default
// ============================================================

template <typename T>
bool ProjectModuleAddDefault(
    Entity *entity)
{
    if (entity == nullptr)
    {
        return false;
    }

    constexpr bool allowsMultiple =
        ComponentRegistrationMeta<T>::allowMultiple;

    if (!ProjectModuleHasRequiredTypes<T>(entity))
    {
        return false;
    }

    if (!allowsMultiple && entity->HasComponent<T>())
    {
        return false;
    }

    entity->AddComponent<T>();

    return entity->HasComponent<T>();
}

// ============================================================
// Apply serialized data
// ============================================================

template <typename T>
void ProjectModuleApplySerialized(Entity *entity, const SerializedComponent &serialized)
{
    if (!entity)
    {
        LOG_ERROR("ProjectModuleApplySerialized: entity is null");
        return;
    }

    T *component = nullptr;

    const std::string componentGuid = serialized.GetGUID();

    constexpr bool allowsMultiple = ComponentRegistrationMeta<T>::allowMultiple;

    if (allowsMultiple)
    {
        if (!componentGuid.empty() && entity->HasComponent<T>(componentGuid))
        {
            component = &entity->GetComponent<T>(componentGuid);
        }
        else
        {
            component = entity->AddComponent<T>(FromGUID(componentGuid));
        }
    }
    else
    {
        if (!entity->HasComponent<T>())
        {
            component = entity->AddComponent<T>(FromGUID(componentGuid));
        }
        else
        {
            component = &entity->GetComponent<T>();
        }
    }

    if (!component)
    {
        LOG_ERROR("ProjectModuleApplySerialized: failed to create/find component");
        return;
    }

    for (const auto &field : component->GetSerializedFields())
    {
        if (!field)
            continue;
        auto it = serialized.GetFields().find(field->GetName());
        if (it != serialized.GetFields().end())
        {
            field->Deserialize(it->second);
        }
    }
}