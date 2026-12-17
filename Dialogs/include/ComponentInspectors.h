#pragma once

#include <functional>
#include <string>
#include <unordered_map>

class Component;
class Entity;

// Editor-only extras drawn under a component's fields in the inspector
// (playback buttons, mode pickers, "Edit Collider" toggles, ...), keyed by
// the component's registered type name.
//
// This used to be Component::DrawEditorButton(), which put ImGui code inside
// every component and therefore inside the exported game. Components now only
// expose plain accessors; the editor decides how to present them.
//
// A project script can add its own:
//
//   ComponentInspectorRegistry::get().Register("Player", [](Component &c, Entity *) {
//       auto &player = static_cast<Player &>(c);
//       ...ImGui...
//   });
class ComponentInspectorRegistry
{
public:
    using Extension = std::function<void(Component &, Entity *owner)>;

    static ComponentInspectorRegistry &get();

    // Adds or replaces the extension for a component type name.
    void Register(const std::string &componentType, Extension extension);

    // Draws the extension for this component's type, if there is one.
    void DrawExtras(Component &component, Entity *owner) const;

private:
    ComponentInspectorRegistry(); // registers the built-in extensions

    std::unordered_map<std::string, Extension> extensions;
};
