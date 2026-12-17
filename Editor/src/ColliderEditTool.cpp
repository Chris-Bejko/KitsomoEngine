#include "ColliderEditTool.h"

#include <algorithm>
#include <cmath>

#include "imgui.h"

#include "BoxCollider.h"
#include "CircleCollider.h"
#include "Engine.h"
#include "Entity.h"
#include "PolygonCollider.h"
#include "ReferenceLookup.h"
#include "Transform.h"

namespace
{
    const sf::Color kBoxColor = sf::Color::Green;
    const sf::Color kCircleColor(0, 255, 128, 255);
    const sf::Color kPolygonColor(255, 165, 0, 255);

    constexpr float kGrabDistance = 8.f; // how close the mouse must be to a handle/edge

    float Length(const sf::Vector2f &v)
    {
        return std::sqrt(v.x * v.x + v.y * v.y);
    }
}

ColliderEditTool &ColliderEditTool::get()
{
    static ColliderEditTool instance;
    return instance;
}

void ColliderEditTool::Begin(Collider *collider)
{
    End();
    editing = collider;
}

void ColliderEditTool::End()
{
    editing = nullptr;
    activeHandle = BoxHandle::None;
    draggingRadius = false;
    selectedVertex = -1;
    hoveredVertex = -1;
    addingVertex = false;
}

bool ColliderEditTool::IsEditingEntity(const Entity *entity) const
{
    return editing && entity && editing->entity == entity;
}

Collider *ColliderEditTool::Current()
{
    // The collider may have been removed, or the scene reloaded (e.g. after
    // Play/Stop), since editing started.
    if (editing && !ReferenceLookup::IsLive(editing))
        End();
    return editing;
}

// ---- Update ---------------------------------------------------------------------

void ColliderEditTool::Update()
{
    Collider *collider = Current();
    if (!collider || !Engine::get().ShowEditorTools())
        return;
    if (ImGui::GetIO().WantCaptureMouse)
        return;

    sf::RenderWindow &window = Engine::get().GetWindow();
    const sf::Vector2f mouse = window.mapPixelToCoords(sf::Mouse::getPosition(window));
    const bool rightDown = sf::Mouse::isButtonPressed(sf::Mouse::Right);
    const bool leftDown = sf::Mouse::isButtonPressed(sf::Mouse::Left);

    switch (collider->GetType())
    {
    case ColliderType::Box:
        UpdateBox(static_cast<BoxCollider &>(*collider), mouse, rightDown);
        break;
    case ColliderType::Circle:
        UpdateCircle(static_cast<CircleCollider &>(*collider), mouse, rightDown);
        break;
    case ColliderType::Polygon:
        UpdatePolygon(static_cast<PolygonCollider &>(*collider), mouse, rightDown, leftDown);
        break;
    }

    wasRightDown = rightDown;
    wasLeftDown = leftDown;
}

ColliderEditTool::BoxHandle ColliderEditTool::HandleAt(const sf::FloatRect &rect, const sf::Vector2f &mouse)
{
    // (not named "near": windows.h defines that as a macro)
    auto isNear = [](float a, float b) { return std::abs(a - b) < kGrabDistance; };
    const bool left = isNear(mouse.x, rect.left);
    const bool right = isNear(mouse.x, rect.left + rect.width);
    const bool top = isNear(mouse.y, rect.top);
    const bool bottom = isNear(mouse.y, rect.top + rect.height);

    if (top && left)
        return BoxHandle::TopLeft;
    if (top && right)
        return BoxHandle::TopRight;
    if (bottom && left)
        return BoxHandle::BottomLeft;
    if (bottom && right)
        return BoxHandle::BottomRight;
    if (top)
        return BoxHandle::Top;
    if (bottom)
        return BoxHandle::Bottom;
    if (left)
        return BoxHandle::Left;
    if (right)
        return BoxHandle::Right;
    return BoxHandle::None;
}

void ColliderEditTool::UpdateBox(BoxCollider &box, const sf::Vector2f &mouse, bool rightDown)
{
    if (!rightDown)
    {
        activeHandle = BoxHandle::None;
        return;
    }

    if (activeHandle == BoxHandle::None)
    {
        activeHandle = HandleAt(box.GetRect(), mouse);
        dragStartMouse = mouse;
        dragStartHitbox = box.GetHitbox();
        if (activeHandle == BoxHandle::None)
            return;
    }

    // Mouse movement in world units -> hitbox units (the hitbox is scaled by the transform).
    sf::Vector2f delta = mouse - dragStartMouse;
    const Vector2F scale = box.entity->transform->scale;
    if (scale.x != 0)
        delta.x /= scale.x;
    if (scale.y != 0)
        delta.y /= scale.y;

    sf::FloatRect hitbox = dragStartHitbox;
    const bool moveTop = activeHandle == BoxHandle::Top || activeHandle == BoxHandle::TopLeft || activeHandle == BoxHandle::TopRight;
    const bool moveBottom = activeHandle == BoxHandle::Bottom || activeHandle == BoxHandle::BottomLeft || activeHandle == BoxHandle::BottomRight;
    const bool moveLeft = activeHandle == BoxHandle::Left || activeHandle == BoxHandle::TopLeft || activeHandle == BoxHandle::BottomLeft;
    const bool moveRight = activeHandle == BoxHandle::Right || activeHandle == BoxHandle::TopRight || activeHandle == BoxHandle::BottomRight;

    if (moveTop)
    {
        hitbox.top += delta.y;
        hitbox.height -= delta.y;
    }
    if (moveBottom)
        hitbox.height += delta.y;
    if (moveLeft)
    {
        hitbox.left += delta.x;
        hitbox.width -= delta.x;
    }
    if (moveRight)
        hitbox.width += delta.x;

    hitbox.width = std::max(hitbox.width, 1.f);
    hitbox.height = std::max(hitbox.height, 1.f);
    box.SetHitbox(hitbox);
}

void ColliderEditTool::UpdateCircle(CircleCollider &circle, const sf::Vector2f &mouse, bool rightDown)
{
    if (!rightDown)
    {
        draggingRadius = false;
        return;
    }

    const float distance = Length(mouse - circle.GetCenter());
    if (!draggingRadius && std::abs(distance - circle.GetRadius()) < kGrabDistance)
        draggingRadius = true;

    if (draggingRadius)
        circle.SetRadius(distance);
}

void ColliderEditTool::UpdatePolygon(PolygonCollider &polygon, const sf::Vector2f &mouse, bool rightDown, bool leftDown)
{
    std::vector<Vector2F> &vertices = polygon.GetLocalVertices();
    const std::vector<Vector2F> world = polygon.GetWorldVertices();
    const Vector2F mouseWorld(mouse.x, mouse.y);

    hoveredVertex = -1;
    for (size_t i = 0; i < world.size(); ++i)
    {
        if ((mouseWorld - world[i]).magnitude() < 10.f)
        {
            hoveredVertex = static_cast<int>(i);
            break;
        }
    }

    // Placing a new vertex: next left click.
    if (addingVertex)
    {
        if (leftDown && !wasLeftDown)
        {
            vertices.push_back(polygon.WorldToLocal(mouseWorld));
            addingVertex = false;
        }
        return;
    }

    if (rightDown && !wasRightDown)
    {
        // Ctrl + right-click deletes (a polygon keeps at least 3 vertices).
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::LControl) && hoveredVertex >= 0 && vertices.size() > 3)
        {
            vertices.erase(vertices.begin() + hoveredVertex);
            hoveredVertex = -1;
            selectedVertex = -1;
            return;
        }
        if (hoveredVertex >= 0)
            selectedVertex = hoveredVertex;
    }

    if (rightDown && selectedVertex >= 0 && selectedVertex < static_cast<int>(vertices.size()))
        vertices[static_cast<size_t>(selectedVertex)] = polygon.WorldToLocal(mouseWorld);

    if (!rightDown)
        selectedVertex = -1;
}

// ---- Draw -----------------------------------------------------------------------

void ColliderEditTool::Draw()
{
    Collider *collider = Current();
    if (!collider || !Engine::get().ShowEditorTools())
        return;

    sf::RenderWindow &window = Engine::get().GetWindow();
    const sf::Vector2f mouse = window.mapPixelToCoords(sf::Mouse::getPosition(window));

    switch (collider->GetType())
    {
    case ColliderType::Box:
        DrawBox(static_cast<BoxCollider &>(*collider), window);
        break;
    case ColliderType::Circle:
        DrawCircle(static_cast<CircleCollider &>(*collider), window);
        break;
    case ColliderType::Polygon:
        DrawPolygon(static_cast<PolygonCollider &>(*collider), window, mouse);
        break;
    }
}

void ColliderEditTool::DrawBox(BoxCollider &box, sf::RenderWindow &window)
{
    const sf::FloatRect rect = box.GetRect();

    sf::RectangleShape outline(sf::Vector2f(rect.width, rect.height));
    outline.setPosition(rect.left, rect.top);
    outline.setFillColor(sf::Color::Transparent);
    outline.setOutlineColor(kBoxColor);
    outline.setOutlineThickness(1.f);
    window.draw(outline);

    const float size = 6.f;
    const sf::Vector2f handles[] = {
        {rect.left, rect.top},
        {rect.left + rect.width / 2, rect.top},
        {rect.left + rect.width, rect.top},
        {rect.left + rect.width, rect.top + rect.height / 2},
        {rect.left + rect.width, rect.top + rect.height},
        {rect.left + rect.width / 2, rect.top + rect.height},
        {rect.left, rect.top + rect.height},
        {rect.left, rect.top + rect.height / 2},
    };
    for (const sf::Vector2f &pos : handles)
    {
        sf::RectangleShape handle(sf::Vector2f(size, size));
        handle.setOrigin(size / 2, size / 2);
        handle.setPosition(pos);
        handle.setFillColor(sf::Color::White);
        handle.setOutlineColor(kBoxColor);
        handle.setOutlineThickness(1.f);
        window.draw(handle);
    }
}

void ColliderEditTool::DrawCircle(CircleCollider &circle, sf::RenderWindow &window)
{
    const float radius = circle.GetRadius();
    sf::CircleShape outline(radius);
    outline.setOrigin(radius, radius);
    outline.setPosition(circle.GetCenter());
    outline.setFillColor(sf::Color::Transparent);
    outline.setOutlineColor(kCircleColor);
    outline.setOutlineThickness(1.f);
    window.draw(outline);
}

void ColliderEditTool::DrawPolygon(PolygonCollider &polygon, sf::RenderWindow &window, const sf::Vector2f &mouse)
{
    const std::vector<Vector2F> world = polygon.GetWorldVertices();

    sf::ConvexShape outline(world.size());
    for (size_t i = 0; i < world.size(); ++i)
        outline.setPoint(i, sf::Vector2f(world[i].x, world[i].y));
    outline.setFillColor(sf::Color::Transparent);
    outline.setOutlineColor(kPolygonColor);
    outline.setOutlineThickness(1.f);
    window.draw(outline);

    for (size_t i = 0; i < world.size(); ++i)
    {
        sf::CircleShape handle(6.f);
        handle.setOrigin(6.f, 6.f);
        handle.setPosition(world[i].x, world[i].y);
        handle.setFillColor(static_cast<int>(i) == selectedVertex ? sf::Color::Yellow : sf::Color::White);
        handle.setOutlineColor(kPolygonColor);
        handle.setOutlineThickness(1.f);
        window.draw(handle);
    }

    if (addingVertex)
    {
        sf::CircleShape preview(5.f);
        preview.setOrigin(5.f, 5.f);
        preview.setPosition(mouse);
        preview.setFillColor(sf::Color(255, 165, 0, 150));
        window.draw(preview);
    }
}
