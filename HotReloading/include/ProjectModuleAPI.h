#pragma once

#include "ComponentRegistry.h"
#include "ComponentTypeRegistry.h"
#include "ProjectComponentRegistration.h"

using RegisterProjectComponentFn = void (*)(const char *, bool, ComponentAddDefaultFn, ComponentApplySerializedFn);

using RegisterProjectComponentsExport = void (*)(RegisterProjectComponentFn);

// ============================================================
// Register project component
//
// THIS DOES BOTH:
//
// 1. ComponentTypeRegistry
// 2. ComponentRegistry
//
// So Player becomes both an ECS component and a
// serializable/inspector component.
// ============================================================

template <typename T>
void RegisterProjectComponent(RegisterProjectComponentFn registerFn, const char *name)
{
    ComponentID id = ComponentTypeRegistry::get().GetOrCreateID(name);

    // Tracked as a project type so the engine can drop it before the module is unloaded.
    ComponentTypeRegistry::get().AssociateProjectType<T>(id);

    registerFn(name, ComponentRegistrationMeta<T>::allowMultiple, &ProjectModuleAddDefault<T>, &ProjectModuleApplySerialized<T>);
}