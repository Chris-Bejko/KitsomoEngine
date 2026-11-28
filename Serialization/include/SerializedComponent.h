#pragma once
#include <map>
#include <string>

#include "nlohmann/json.hpp"

// One component's saved state: type, GUID and its fields as typed JSON.
class SerializedComponent
{
public:
    SerializedComponent() = default;

    SerializedComponent(
        const std::string& componentName,
        const std::string& guid)
        : componentName(componentName), guid(guid)
    {
    }

    const std::string& GetType() const
    {
        return componentName;
    }

    const std::string& GetGUID() const
    {
        return guid;
    }

    std::map<std::string, nlohmann::json>& GetFields()
    {
        return fields;
    }

    const std::map<std::string, nlohmann::json>& GetFields() const
    {
        return fields;
    }

    void SetType(const std::string& name)
    {
        componentName = name;
    }

    void SetGUID(const std::string& value)
    {
        guid = value;
    }

    void AddSerializedField(const std::string& name, const nlohmann::json& value)
    {
        fields[name] = value;
    }

private:
    std::string componentName;
    std::string guid;
    std::map<std::string, nlohmann::json> fields;
};