#include "BoxCollider.h"
#include "Engine.h"
#include "Sprite.h"
#include "CollisionSystem.h"
#include "ComponentRegistry.h"

DECLARE_COMPONENT_RULES(BoxCollider, true)
REGISTER_COMPONENT(BoxCollider)
REGISTER_SERIALIZABLE_COMPONENT(BoxCollider)

BoxCollider::BoxCollider()
{
    configuredHitbox = true;
    hitbox = sf::FloatRect(0, 0, 0, 0);
    collisionTag = "Enter tag";
    isTrigger = false;
}
BoxCollider::BoxCollider(std::string tag, bool isTrigger)
{
    collisionTag = tag;
    configuredHitbox = false;
    this->isTrigger = isTrigger;
}

BoxCollider::BoxCollider(const std::string tag, sf::FloatRect hitbox, bool isTrigger)
{
    collisionTag = tag;
    this->hitbox = hitbox;
    configuredHitbox = true;
}

bool BoxCollider::Init()
{
    Collider::Init();
    if (entity->HasComponent<Sprite>())
    {
        if (!configuredHitbox)
        {
            hitbox = entity->GetComponent<Sprite>().GetGlobalBounds();
        }
    }

    Field("hitbox.top", hitbox.top);
    Field("hitbox.left", hitbox.left);
    Field("hitbox.width", hitbox.width);
    Field("hitbox.height", hitbox.height);
    return true;
}

std::string BoxCollider::GetCollisionTag()
{
    return collisionTag;
}

sf::FloatRect BoxCollider::GetRect()
{
    if (hitbox.width == 0 && hitbox.height == 0 && entity && entity->HasComponent<Sprite>())
    {
        hitbox = entity->GetComponent<Sprite>().GetGlobalBounds();
    }
    if (entity && entity->HasComponent<Sprite>())
    {
        return entity->GetComponent<Sprite>().TranslateHitbox(hitbox);
    }
    return hitbox;
}

bool BoxCollider::Intersects(Collider &other)
{
    if (other.GetType() == ColliderType::Box)
        return CollisionSystem::get().AABB(GetBounds(), other.GetBounds());

    if (other.GetType() == ColliderType::Circle)
        return CollisionSystem::get().AABBvsCircle(
            GetBounds(),
            other.GetBounds().getPosition() + sf::Vector2f(other.GetBounds().width / 2.f, other.GetBounds().height / 2.f),
            other.GetBounds().width / 2.f);

    return false;
}

sf::FloatRect BoxCollider::GetBounds()
{
    return GetRect();
}

