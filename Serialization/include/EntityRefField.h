#pragma once

#include <functional>
#include <string>

#include "SerializedField.h"

// Entity* or Handle<Entity> member, stored as the entity's GUID (or null).
//
// The member is accessed through a getter/setter made by
// SerializableScript::Field, so one field type serves both kinds of member.
class EntityRefField : public SerializedField
{
public:
    using Getter = std::function<Entity *()>;
    using Setter = std::function<void(Entity *)>;

    EntityRefField(const char *name, Getter get, Setter set)
        : SerializedField(name), get(std::move(get)), set(std::move(set))
    {
    }

    // A raw Entity* member.
    EntityRefField(const char *name, Entity *&value)
        : EntityRefField(
              name, [slot = &value]() { return *slot; }, [slot = &value](Entity *e) { *slot = e; })
    {
    }

    const char *GetTypeName() const override { return "entity_ref"; }

    json Serialize() const override;
    bool Deserialize(const json &input) override;
    void Resolve() override;

    // ---- editor API --------------------------------------------------------
    Entity *Get() const { return get(); }
    void Set(Entity *entity);

    // Drops a pointer to an entity that no longer exists, re-links an
    // unresolved GUID if its entity has appeared, and records changes a
    // script made to the pointer. Safe to call every frame (unlike Resolve,
    // which would undo such changes).
    void Refresh();

    // A GUID is stored but no such entity exists (shown as "NOT FOUND").
    bool IsMissing() const { return get() == nullptr && !guid.empty(); }

private:
    Getter get;
    Setter set;
    std::string guid;
};
