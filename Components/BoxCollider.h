#pragma once

#include <string>
#include <vector>
#include "Component.h"
#include <SFML/Graphics.hpp>
#include "Collider.h"

// Axis-aligned box collider. The hitbox is in the sprite's local space when
// the entity has a Sprite (so it follows the sprite's transform), otherwise
// it is a world-space rectangle. Editing in the scene view is done by the
// editor's ColliderEditTool through GetHitbox()/SetHitbox().
class BoxCollider : public Collider
{
public:
	BoxCollider();

	BoxCollider(std::string tag, bool isTrigger = false);

	BoxCollider(const std::string tag, sf::FloatRect hitbox, bool isTrigger = false);

	virtual ~BoxCollider() = default;

	bool Init() override;

	bool Intersects(Collider &other) override;
	sf::FloatRect GetBounds() override;
	ColliderType GetType() override { return ColliderType::Box; }

	std::string GetCollisionTag();

	// World-space rectangle used for collision.
	sf::FloatRect GetRect();

	// Local hitbox, as serialized.
	sf::FloatRect GetHitbox() const { return hitbox; }
	void SetHitbox(const sf::FloatRect &value) { hitbox = value; }

private:
	sf::FloatRect hitbox;
	bool configuredHitbox = false;
};
