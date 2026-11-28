#pragma once
#include <algorithm>
#include "../Collision/Collider.h"

// Circle collider centred on the entity. Editing in the scene view is done by
// the editor's ColliderEditTool through GetRadius()/SetRadius().
class CircleCollider : public Collider
{
public:
    CircleCollider();
    CircleCollider(std::string tag, float radius, bool isTrigger = false);

    bool Init() override;

    bool Intersects(Collider& other) override;
    sf::FloatRect GetBounds() override;
    ColliderType GetType() override { return ColliderType::Circle; }

    float GetRadius() { return radius; }
    void SetRadius(float value) { radius = std::max(1.f, value); }
    sf::Vector2f GetCenter();

private:
    float radius = 50.f;
    bool configuredRadius = false;
};
