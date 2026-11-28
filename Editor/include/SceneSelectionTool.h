#pragma once

#include <string>

#include <SFML/Graphics.hpp>

class Entity;

// Scene-view mouse interaction in edit mode:
//   - click an entity to select it, double-click to focus the camera on it
//   - press and hold, then drag, to move it (UI elements move their anchor)
//   - entities with nothing visible (Camera, managers, empty parents) get a
//     small fixed-size icon so they can be seen and clicked
//
// This used to be the EditorSprite component, which the Entity constructor
// attached to every entity, so editor code ran inside every entity of the
// exported game and each entity handled the mouse on its own. Now there is
// one tool, owned by the editor, that picks one entity per click.
class SceneSelectionTool
{
public:
    static SceneSelectionTool &get();

    // Call once per frame in edit mode, after the entities' updateEngine.
    void Update(float dt);

    // Draws the icons of otherwise-invisible entities (edit mode only).
    void Draw();

    // Forget any in-progress drag (scene unload, play mode, ...).
    void Reset();

private:
    SceneSelectionTool() = default;

    void EnsureIconLoaded(); // (not "LoadIcon": windows.h defines that as a macro)
    bool HasOwnVisual(Entity *entity) const;
    sf::FloatRect IconBounds(Entity *entity) const;
    bool IsUnderMouse(Entity *entity, const sf::Vector2f &mouseWorld, const sf::Vector2f &mouseScreen) const;
    Entity *PickEntity(const sf::Vector2f &mouseWorld, const sf::Vector2f &mouseScreen) const;
    void DragTo(Entity *entity, const sf::Vector2f &mouseWorld, const sf::Vector2f &mouseScreen) const;

    // Icon on screen, independent of zoom and of the entity's own scale.
    static constexpr float kIconPixels = 24.f;
    // Hold this long before a press becomes a drag (a quick click only selects).
    static constexpr float kDragDelay = 0.15f;
    static constexpr float kDoubleClickSeconds = 0.3f;

    sf::Texture *icon = nullptr;
    bool iconLoaded = false;

    // Current press/drag. Tracked by GUID: the entity may be deleted meanwhile.
    std::string targetGUID;
    bool wasPressed = false;
    bool pendingDrag = false;
    bool dragging = false;
    float holdTime = 0.f;
    sf::Vector2f grabOffsetWorld;   // mouse - entity position, world entities
    sf::Vector2f dragStartMouse;    // screen-space mouse at press, UI entities
    sf::Vector2f dragStartAnchor;   // UI anchor offset at press

    std::string lastClickGUID;
    float lastClickTime = -1.f;
    float clock = 0.f;
};
