#pragma once

#include <functional>
#include <string>
#include <unordered_map>

class Entity;
class SerializableScript;
class SerializedField;

// Where a field is being drawn.
struct FieldDrawContext
{
    Entity *entity = nullptr;
    SerializableScript *script = nullptr;
    std::string fieldId; // unique ImGui ID suffix for this field instance
};

// Editor-side inspector drawing for serialized fields, keyed by
// SerializedField::GetTypeName() ("int", "entity_ref", "list<float>", ...).
//
// Fields themselves are data only; everything ImGui lives here. String keys
// (rather than std::type_index) also stay valid for fields whose template
// code was instantiated inside the game-scripts DLL.
//
// Custom field type? Return a new name from GetTypeName() and register:
//
//   FieldDrawerRegistry::get().Register("color", [](SerializedField &f, const FieldDrawContext &ctx) {
//       auto &color = static_cast<ColorField &>(f);
//       ...ImGui...
//   });
//
// Types with no drawer get a read-only fallback that shows the JSON value.
class FieldDrawerRegistry
{
public:
    using Drawer = std::function<void(SerializedField &, const FieldDrawContext &)>;

    static FieldDrawerRegistry &get();

    // Adds or replaces the drawer for a type name.
    void Register(const std::string &typeName, Drawer drawer);
    bool Has(const std::string &typeName) const;

    void Draw(SerializedField &field, const FieldDrawContext &context) const;

private:
    FieldDrawerRegistry(); // registers the built-in drawers

    std::unordered_map<std::string, Drawer> drawers;
};
