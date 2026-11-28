#pragma once

#include <functional>
#include <string>

#include "SerializedField.h"

class Component;

// T* member (T derives from Component), stored as
// {"entity": entityGUID, "component": componentGUID} or null.
//
// The member is accessed through a typed getter/setter created by
// SerializableScript::Field<T>, so assigning a component of the wrong type
// is rejected instead of being reinterpret_cast into the T* slot.
class ComponentRefField : public SerializedField
{
public:
    using Getter = std::function<Component *()>;
    using Setter = std::function<bool(Component *)>; // false if wrong type

    ComponentRefField(const char *name, Getter get, Setter set, std::string typeHint)
        : SerializedField(name), get(std::move(get)), set(std::move(set)), typeHint(std::move(typeHint))
    {
    }

    const char *GetTypeName() const override { return "component_ref"; }

    json Serialize() const override;
    bool Deserialize(const json &input) override;
    void Resolve() override;

    // ---- editor API --------------------------------------------------------
    Component *Get() const { return get(); }
    bool Set(Component *component); // false if the component is the wrong type
    void Refresh();                 // see EntityRefField::Refresh
    bool IsMissing() const { return get() == nullptr && !componentGUID.empty(); }

    // Registered name of the referenced type ("Sprite"); "" accepts any.
    const std::string &GetTypeHint() const { return typeHint; }

private:
    Getter get;
    Setter set;
    std::string typeHint;
    std::string entityGUID;
    std::string componentGUID;
};
