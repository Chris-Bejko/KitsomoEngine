#pragma once

#include <string>
#include <vector>

#include "SerializedField.h"

// std::vector<Entity*> member, stored as an array of entity GUIDs. On load,
// entries whose entity does not exist are dropped (as before), so scripts
// never see null entries they did not put there.
class EntityVectorField : public SerializedField
{
public:
    EntityVectorField(const char *name, std::vector<Entity *> *value) : SerializedField(name), value(value) {}

    const char *GetTypeName() const override { return "list<entity>"; }

    json Serialize() const override;
    bool Deserialize(const json &input) override;
    void Resolve() override;

    // ---- editor API: keeps the stored GUIDs in sync with the pointers ------
    // (The old inspector called Resolve() every frame, which rebuilt the list
    //  from the last *loaded* GUIDs and wiped every drop or "+ Add".)
    size_t Size() const { return value->size(); }
    Entity *Get(size_t i) const { return (*value)[i]; }
    void Set(size_t i, Entity *entity);
    void Add();
    void Remove(size_t i);
    void Refresh(); // drop dead pointers, re-link GUIDs, record script edits

private:
    void SyncSize();

    std::vector<Entity *> *value;
    std::vector<std::string> guids; // parallel to *value ("" = empty slot)
};
