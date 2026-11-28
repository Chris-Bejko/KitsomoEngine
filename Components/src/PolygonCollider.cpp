#include "PolygonCollider.h"
#include "Engine.h"
#include "Logger.h"
#include <cmath>
#include <limits>
#include "Transform.h"
#include "ComponentRegistry.h"

DECLARE_COMPONENT_RULES(PolygonCollider, true)
REGISTER_COMPONENT(PolygonCollider)
REGISTER_SERIALIZABLE_COMPONENT(PolygonCollider)

PolygonCollider::PolygonCollider()
{
    collisionTag = "default";
    isTrigger = false;
}

PolygonCollider::PolygonCollider(std::string tag, std::vector<Vector2F> verts, bool isTrigger)
{
    collisionTag = tag;
    this->vertices = verts;
    this->isTrigger = isTrigger;
}

bool PolygonCollider::Init()
{
    Collider::Init();
    if (vertices.empty())
    {
        vertices = {
            Vector2F(0, -50),
            Vector2F(50, 50),
            Vector2F(-50, 50)};
    }
    Field("vertices", vertices);
    return true;
}

std::vector<Vector2F> PolygonCollider::GetWorldVertices()
{
    std::vector<Vector2F> worldVerts;
    Vector2F worldPos = entity->transform->GetWorldPosition();
    float worldRot = entity->transform->GetWorldRotation();
    Vector2F worldScale = entity->transform->GetWorldScale();

    float rad = worldRot * 3.14159f / 180.f;
    float cosR = cos(rad);
    float sinR = sin(rad);

    for (auto &v : vertices)
    {
        float scaledX = v.x * worldScale.x;
        float scaledY = v.y * worldScale.y;
        float rotatedX = scaledX * cosR - scaledY * sinR;
        float rotatedY = scaledX * sinR + scaledY * cosR;
        worldVerts.push_back(Vector2F(worldPos.x + rotatedX, worldPos.y + rotatedY));
    }
    return worldVerts;
}

Vector2F PolygonCollider::WorldToLocal(Vector2F worldPoint)
{
    const Vector2F worldPos = entity->transform->GetWorldPosition();
    const Vector2F worldScale = entity->transform->GetWorldScale();
    const float rad = entity->transform->GetWorldRotation() * 3.14159f / 180.f;
    const float cosR = cos(-rad);
    const float sinR = sin(-rad);
    const float dx = worldPoint.x - worldPos.x;
    const float dy = worldPoint.y - worldPos.y;
    return Vector2F((dx * cosR - dy * sinR) / worldScale.x, (dx * sinR + dy * cosR) / worldScale.y);
}

sf::FloatRect PolygonCollider::GetBounds()
{
    auto worldVerts = GetWorldVertices();
    if (worldVerts.empty())
        return sf::FloatRect();

    float minX = worldVerts[0].x, maxX = worldVerts[0].x;
    float minY = worldVerts[0].y, maxY = worldVerts[0].y;
    for (auto &v : worldVerts)
    {
        minX = std::min(minX, v.x);
        maxX = std::max(maxX, v.x);
        minY = std::min(minY, v.y);
        maxY = std::max(maxY, v.y);
    }
    return sf::FloatRect(minX, minY, maxX - minX, maxY - minY);
}

std::vector<Vector2F> PolygonCollider::GetAxes(const std::vector<Vector2F> &worldVerts)
{
    std::vector<Vector2F> axes;
    for (size_t i = 0; i < worldVerts.size(); i++)
    {
        Vector2F edge = worldVerts[(i + 1) % worldVerts.size()] - worldVerts[i];
        Vector2F normal(-edge.y, edge.x);
        float len = std::sqrt(normal.x * normal.x + normal.y * normal.y);
        if (len > 0)
        {
            normal.x /= len;
            normal.y /= len;
        }
        axes.push_back(normal);
    }
    return axes;
}

void PolygonCollider::Project(const std::vector<Vector2F> &verts, Vector2F axis, float &min, float &max)
{
    min = max = (verts[0].x * axis.x + verts[0].y * axis.y);
    for (auto &v : verts)
    {
        float proj = v.x * axis.x + v.y * axis.y;
        min = std::min(min, proj);
        max = std::max(max, proj);
    }
}

bool PolygonCollider::SATvsPolygon(PolygonCollider &other)
{
    auto vertsA = GetWorldVertices();
    auto vertsB = other.GetWorldVertices();
    for (auto &axes : {GetAxes(vertsA), GetAxes(vertsB)})
    {
        for (auto &axis : axes)
        {
            float minA, maxA, minB, maxB;
            Project(vertsA, axis, minA, maxA);
            Project(vertsB, axis, minB, maxB);
            if (maxA < minB || maxB < minA)
                return false;
        }
    }
    return true;
}

bool PolygonCollider::SATvsBox(sf::FloatRect box)
{
    std::vector<Vector2F> boxVerts = {
        {box.left, box.top},
        {box.left + box.width, box.top},
        {box.left + box.width, box.top + box.height},
        {box.left, box.top + box.height}};
    auto vertsA = GetWorldVertices();
    for (auto &axes : {GetAxes(vertsA), GetAxes(boxVerts)})
    {
        for (auto &axis : axes)
        {
            float minA, maxA, minB, maxB;
            Project(vertsA, axis, minA, maxA);
            Project(boxVerts, axis, minB, maxB);
            if (maxA < minB || maxB < minA)
                return false;
        }
    }
    return true;
}

bool PolygonCollider::SATvsCircle(Vector2F center, float radius)
{
    auto worldVerts = GetWorldVertices();
    for (size_t i = 0; i < worldVerts.size(); i++)
    {
        Vector2F edge = worldVerts[(i + 1) % worldVerts.size()] - worldVerts[i];
        Vector2F axis(-edge.y, edge.x);
        float len = std::sqrt(axis.x * axis.x + axis.y * axis.y);
        if (len > 0)
        {
            axis.x /= len;
            axis.y /= len;
        }

        float minA, maxA;
        Project(worldVerts, axis, minA, maxA);
        float circleProj = center.x * axis.x + center.y * axis.y;
        if (maxA < circleProj - radius || circleProj + radius < minA)
            return false;
    }

    float minDist = std::numeric_limits<float>::max();
    Vector2F closestVert;
    for (auto &v : worldVerts)
    {
        Vector2F diff = center - v;
        float dist = diff.x * diff.x + diff.y * diff.y;
        if (dist < minDist)
        {
            minDist = dist;
            closestVert = v;
        }
    }

    Vector2F axis = center - closestVert;
    float len = std::sqrt(axis.x * axis.x + axis.y * axis.y);
    if (len > 0)
    {
        axis.x /= len;
        axis.y /= len;
    }

    float minA, maxA;
    Project(worldVerts, axis, minA, maxA);
    float circleProj = center.x * axis.x + center.y * axis.y;
    if (maxA < circleProj - radius || circleProj + radius < minA)
        return false;
    return true;
}

bool PolygonCollider::Intersects(Collider &other)
{
    if (other.GetType() == ColliderType::Polygon)
        return SATvsPolygon(static_cast<PolygonCollider &>(other));
    if (other.GetType() == ColliderType::Box)
        return SATvsBox(other.GetBounds());
    if (other.GetType() == ColliderType::Circle)
    {
        sf::FloatRect b = other.GetBounds();
        return SATvsCircle(Vector2F(b.left + b.width / 2.f, b.top + b.height / 2.f), b.width / 2.f);
    }
    return false;
}

