#pragma once
#include "Collider.h"
#include "Vector2.h"
#include <vector>

// Convex polygon collider (SAT), vertices in the entity's local space.
// Editing in the scene view is done by the editor's ColliderEditTool through
// GetLocalVertices() and WorldToLocal().
class PolygonCollider : public Collider
{
public:
    PolygonCollider();
    PolygonCollider(std::string tag, std::vector<Vector2F> vertices, bool isTrigger = false);

    bool Init() override;

    bool Intersects(Collider &other) override;
    sf::FloatRect GetBounds() override;
    ColliderType GetType() override { return ColliderType::Polygon; }

    std::vector<Vector2F> GetWorldVertices();
    std::vector<Vector2F> &GetLocalVertices() { return vertices; }

    // World point -> the entity's local space (inverse of GetWorldVertices).
    Vector2F WorldToLocal(Vector2F worldPoint);

private:
    std::vector<Vector2F> vertices;

    std::vector<Vector2F> GetAxes(const std::vector<Vector2F> &worldVerts);
    void Project(const std::vector<Vector2F> &verts, Vector2F axis, float &min, float &max);
    bool SATvsPolygon(PolygonCollider &other);
    bool SATvsBox(sf::FloatRect box);
    bool SATvsCircle(Vector2F center, float radius);
};
