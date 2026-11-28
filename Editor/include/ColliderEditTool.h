#pragma once

#include <SFML/Graphics.hpp>

class Collider;
class BoxCollider;
class CircleCollider;
class PolygonCollider;
class Entity;

// Scene-view editing of a collider's shape (edit mode only):
//   Box      right-drag the edge/corner handles to resize the hitbox
//   Circle   right-drag the outline to change the radius
//   Polygon  right-drag a vertex to move it, Ctrl+right-click to delete one,
//            "Add vertex" then left-click to place a new one
//
// One collider at a time; started from its inspector ("Edit Collider").
//
// This used to live inside BoxCollider/CircleCollider/PolygonCollider
// (an editMode flag, mouse handling, SFML outline shapes, ImGui checks), so
// every collider in the exported game carried editor code. The colliders now
// only hold their shape; this tool reads and writes it through their API.
class ColliderEditTool
{
public:
    static ColliderEditTool &get();

    void Begin(Collider *collider);
    void End();

    bool IsEditing(const Collider *collider) const { return collider && collider == editing; }
    bool IsEditingAny() const { return editing != nullptr; }
    bool IsEditingEntity(const Entity *entity) const;

    // Polygon only: next left-click in the viewport adds a vertex.
    bool IsAddingVertex() const { return addingVertex; }
    void SetAddingVertex(bool value) { addingVertex = value; }

    // Call once per frame in edit mode.
    void Update();
    void Draw();

private:
    ColliderEditTool() = default;

    // The collider being edited, or null if it no longer exists.
    Collider *Current();

    void UpdateBox(BoxCollider &box, const sf::Vector2f &mouse, bool rightDown);
    void UpdateCircle(CircleCollider &circle, const sf::Vector2f &mouse, bool rightDown);
    void UpdatePolygon(PolygonCollider &polygon, const sf::Vector2f &mouse, bool rightDown, bool leftDown);

    void DrawBox(BoxCollider &box, sf::RenderWindow &window);
    void DrawCircle(CircleCollider &circle, sf::RenderWindow &window);
    void DrawPolygon(PolygonCollider &polygon, sf::RenderWindow &window, const sf::Vector2f &mouse);

    enum class BoxHandle
    {
        None,
        Top,
        Bottom,
        Left,
        Right,
        TopLeft,
        TopRight,
        BottomLeft,
        BottomRight,
    };
    static BoxHandle HandleAt(const sf::FloatRect &rect, const sf::Vector2f &mouse);

    Collider *editing = nullptr;

    bool wasRightDown = false;
    bool wasLeftDown = false;

    // Box
    BoxHandle activeHandle = BoxHandle::None;
    sf::Vector2f dragStartMouse;
    sf::FloatRect dragStartHitbox;

    // Circle
    bool draggingRadius = false;

    // Polygon
    int selectedVertex = -1;
    int hoveredVertex = -1;
    bool addingVertex = false;
};
