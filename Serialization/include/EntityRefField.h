#pragma once

#include <string>

#include "SerializedField.h"

// Entity* member, stored as the entity's GUID (or null).
class EntityRefField : public SerializedField
{
public:
    EntityRefField(const char *name, Entity *&value) : SerializedField(name), value(&value) {}

    const char *GetTypeName() const override { return "entity_ref"; }

    json Serialize() const override;
    bool Deserialize(const json &input) override;
    void Resolve() override;

    // ---- editor API --------------------------------------------------------
    Entity *Get() const { return *value; }
    void Set(Entity *entity);

    // Drops a pointer to an entity that no longer exists, re-links an
    // unresolved GUID if its entity has appeared, and records changes a
    // script made to the pointer. Safe to call every frame (unlike Resolve,
    // which would undo such changes).
    void Refresh();

    // A GUID is stored but no such entity exists (shown as "NOT FOUND").
    bool IsMissing() const { return *value == nullptr && !guid.empty(); }

private:
    Entity **value;
    std::string guid;
};
