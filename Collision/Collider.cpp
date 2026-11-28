#include "Collider.h"
#include "CollisionSystem.h"

Collider::Collider()
    : colliderID(CollisionSystem::get().RegisterCollider(this))
{
}

Collider::~Collider()
{
    CollisionSystem::get().UnregisterCollider(colliderID);
}

