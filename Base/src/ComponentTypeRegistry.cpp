#include "ComponentTypeRegistry.h"

ComponentTypeRegistry&
ComponentTypeRegistry::get()
{
    static ComponentTypeRegistry instance;
    return instance;
}


ComponentID
ComponentTypeRegistry::GetOrCreateID(
    const std::string& name)
{
    auto it = nameToID.find(name);

    if (it != nameToID.end())
    {
        return it->second;
    }

    if (nextID >= maxComponents)
    {
        return INVALID_COMPONENT_ID;
    }

    ComponentID id = nextID++;

    nameToID[name] = id;
    idToName.push_back(name);

    return id;
}


ComponentID
ComponentTypeRegistry::GetIDByType(
    const std::type_index& type) const
{
    auto it = typeIDs.find(type);

    return it == typeIDs.end() ? INVALID_COMPONENT_ID : it->second;
}


const std::string&
ComponentTypeRegistry::GetName(
    ComponentID id) const
{
    static const std::string empty;

    return id < idToName.size() ? idToName[id] : empty;
}


std::string
ComponentTypeRegistry::GetTypeName(
    const std::type_info& type) const
{
    const ComponentID id = GetIDByType(std::type_index(type));

    if (id != INVALID_COMPONENT_ID)
    {
        return GetName(id);
    }

    // Unregistered: fall back to the compiler's name. MSVC prefixes
    // "class " / "struct "; other compilers return a mangled name.
    std::string name = type.name();

    for (const char *prefix : {"class ", "struct "})
    {
        const std::string p(prefix);

        if (name.compare(0, p.size(), p) == 0)
        {
            name.erase(0, p.size());
            break;
        }
    }

    return name;
}


ComponentID
ComponentTypeRegistry::GetID(
    const std::string& name) const
{
    auto it = nameToID.find(name);

    if (it == nameToID.end())
    {
        return INVALID_COMPONENT_ID;
    }

    return it->second;
}


void
ComponentTypeRegistry::UnregisterProjectTypes(
    const std::vector<std::type_index>& types)
{
    for (const auto& type : types)
    {
        typeIDs.erase(type);
    }
}

void
ComponentTypeRegistry::UnregisterAllProjectTypes()
{
    UnregisterProjectTypes(projectTypes);
    projectTypes.clear();
}
