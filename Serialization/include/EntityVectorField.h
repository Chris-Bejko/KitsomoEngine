#pragma once

#include <string>
#include <vector>

#include "Handle.h"
#include "SerializedField.h"

// A list of entity references: std::vector<Entity*> or
// std::vector<Handle<Entity>>, stored as an array of entity GUIDs. On load,
// entries whose entity does not exist are dropped (as before), so scripts
// never see empty entries they did not put there.
//
// This base holds the format and the GUIDs (and is what the inspector
// draws); EntityVectorFieldOf<Element> below adapts it to the member's type.
class EntityVectorField : public SerializedField
{
public:
    using SerializedField::SerializedField;

    const char *GetTypeName() const override { return "list<entity>"; }

    json Serialize() const override;
    bool Deserialize(const json &input) override;
    void Resolve() override;

    // ---- editor API: keeps the stored GUIDs in sync with the list ----------
    // (The old inspector called Resolve() every frame, which rebuilt the list
    //  from the last *loaded* GUIDs and wiped every drop or "+ Add".)
    size_t Size() const { return ElementCount(); }
    Entity *Get(size_t i) const { return ElementAt(i); }
    void Set(size_t i, Entity *entity);
    void Add();
    void Remove(size_t i);
    void Refresh(); // drop dead entries, re-link GUIDs, record script edits

protected:
    // The member list, whatever its element type.
    virtual size_t ElementCount() const = 0;
    virtual Entity *ElementAt(size_t i) const = 0;
    virtual void SetElement(size_t i, Entity *entity) = 0;
    virtual void ResizeElements(size_t count) = 0; // new entries are empty
    virtual void EraseElement(size_t i) = 0;

private:
    void SyncSize();

    std::vector<std::string> guids; // parallel to the list ("" = empty slot)
};

// Element is Entity* or Handle<Entity>.
template <typename Element>
class EntityVectorFieldOf final : public EntityVectorField
{
public:
    EntityVectorFieldOf(const char *name, std::vector<Element> *value) : EntityVectorField(name), value(value) {}

protected:
    size_t ElementCount() const override { return value->size(); }
    Entity *ElementAt(size_t i) const override { return RawPointer((*value)[i]); }
    void SetElement(size_t i, Entity *entity) override { (*value)[i] = entity; }
    void ResizeElements(size_t count) override { value->resize(count, Element{}); }
    void EraseElement(size_t i) override { value->erase(value->begin() + static_cast<std::ptrdiff_t>(i)); }

private:
    std::vector<Element> *value;
};
