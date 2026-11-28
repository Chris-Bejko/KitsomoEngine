#pragma once

#include <string>

#include "FieldJson.h"
#include "Logger.h"

class Entity;
class SerializableScript;

// One serialized member of a component: its name, how it is written to and
// read from JSON, and how references are re-linked after loading.
//
// This is data only. How a field is drawn in the inspector lives on the
// editor side (FieldDrawerRegistry, keyed by GetTypeName()), so the runtime
// and the serialization code never depend on ImGui.
class SerializedField
{
public:
    using json = nlohmann::json;

    explicit SerializedField(const char *name) : name(name) {}
    virtual ~SerializedField() = default;

    SerializedField(const SerializedField &) = delete;
    SerializedField &operator=(const SerializedField &) = delete;

    // Stable name of this field's kind ("int", "float", "entity_ref",
    // "list<int>", ...). The editor picks a drawer by it; custom field types
    // just return their own name and register a drawer for it.
    virtual const char *GetTypeName() const = 0;

    // Typed JSON value (number, bool, string, array, object or null).
    virtual json Serialize() const = 0;

    // Reads a value written by Serialize(), or the legacy all-strings form
    // from scene format v1. On a mismatch (wrong type, unparsable text) it
    // logs a warning naming the field, KEEPS the current value, and returns
    // false, instead of silently zeroing it.
    virtual bool Deserialize(const json &value) = 0;

    // Re-links references (entity/component GUIDs -> pointers) after load.
    virtual void Resolve() {}

    const char *GetName() const { return name; }

protected:
    bool RejectValue(const json &value, const char *expected) const
    {
        LOG_WARNING("Field '", name, "': expected ", expected, ", got ", FieldJson::TypeOf(value), " ",
                    value.dump(), ". Keeping the current value.");
        return false;
    }

    const char *name;
};
