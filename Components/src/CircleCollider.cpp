#include "CircleCollider.h"
#include "Engine.h"
#include "Sprite.h"
#include "CollisionSystem.h"
#include "ComponentRegistry.h"

DECLARE_COMPONENT_RULES(CircleCollider, true)
REGISTER_COMPONENT(CircleCollider)
REGISTER_SERIALIZABLE_COMPONENT(CircleCollider)

CircleCollider::CircleCollider()
{
    collisionTag = "default";
    isTrigger = false;
}

CircleCollider::CircleCollider(std::string tag, float radius, bool isTrigger)
{
    collisionTag = tag;
    this->radius = radius;
    this->isTrigger = isTrigger;
    configuredRadius = true;
}

bool CircleCollider::Init()
{
    Collider::Init();
    if (!configuredRadius && entity->HasComponent<Sprite>())
    {
        auto bounds = entity->GetComponent<Sprite>().GetGlobalBounds();
        radius = std::min(bounds.width, bounds.height) / 2.f;
    }

    Field("radius", radius);
    return true;
}

sf::Vector2f CircleCollider::GetCenter()
{
    return sf::Vector2f(
        entity->transform->position.x,
        entity->transform->position.y);
}

sf::FloatRect CircleCollider::GetBounds()
{
    return sf::FloatRect(
        GetCenter().x - radius,
        GetCenter().y - radius,
        radius * 2.f,
        radius * 2.f);
}

bool CircleCollider::Intersects(Collider &other)
{
    if (other.GetType() == ColliderType::Circle)
    {
        auto &circle = static_cast<CircleCollider &>(other);
        sf::Vector2f diff = GetCenter() - circle.GetCenter();
        float dist = std::sqrt(diff.x * diff.x + diff.y * diff.y);
        return dist < (radius + circle.GetRadius());
    }
    if (other.GetType() == ColliderType::Box)
    {
        return CollisionSystem::get().AABBvsCircle(other.GetBounds(), GetCenter(), radius);
    }
    return false;
}

