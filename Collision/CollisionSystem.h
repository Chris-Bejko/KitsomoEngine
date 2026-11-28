#pragma once
#include "System.h"
#include "BroadphaseGrid.h"
#include "SFML/Graphics.hpp"
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

class Collider;
class Entity;

// Collision detection, response and callbacks for one physics step.
//
//  Step():
//   1. Gather every collider on every active entity (all of them, not just
//      the first per entity).
//   2. Broadphase: uniform grid over the colliders' bounds -> candidate pairs.
//   3. Narrowphase: exact shape test (CheckCollision) on each candidate.
//   4. Resolve physics for solid (non-trigger) contacts.
//   5. Dispatch Enter/Stay/Exit callbacks, after detection, so callbacks may
//      spawn/destroy entities or remove components safely.
//
// Contacts are keyed by collider IDs, not pointers. Colliders register on
// construction and unregister on destruction, and every callback re-looks up
// both colliders by ID first, so a collider that is gone (even one destroyed
// by an earlier callback in the same step) is skipped, never dereferenced.
//
// Callback rule (as in Unity): if either collider is a trigger, the contact
// is a trigger contact and BOTH sides get OnTrigger*; otherwise both get
// OnCollision* and the contact is resolved physically.
class CollisionSystem : public System
{
public:
	using ColliderID = std::uint32_t;

	CollisionSystem() = default;
	~CollisionSystem() = default;

	static CollisionSystem &get();

	void Update() override final;

	// One physics step over the scene's entities.
	void Step(const std::vector<std::unique_ptr<Entity>> &entities);

	// Forget all ongoing contacts without firing Exit (scene unload / reset).
	void ClearContacts();

	// Grid cell size in world units; roughly a typical collider's size.
	void SetCellSize(float size) { grid.SetCellSize(size); }

	// Called by Collider's constructor/destructor.
	ColliderID RegisterCollider(Collider *collider);
	void UnregisterCollider(ColliderID id);

	// Number of ongoing contacts (for tests/debug UI).
	size_t GetContactCount() const { return contacts.size(); }

	// Narrowphase / response helpers.
	bool CheckCollision(Collider *a, Collider *b);
	bool AABB(sf::FloatRect a, sf::FloatRect b);
	bool AABBvsCircle(sf::FloatRect box, sf::Vector2f circlePos, float radius);

	void ResolveCollision(Collider *a, Collider *b);
	sf::Vector2f GetCollisionNormal(Collider *a, Collider *b);
	float GetPenetrationDepth(Collider *a, Collider *b);

private:
	struct Contact
	{
		ColliderID a = 0;
		ColliderID b = 0;
		bool trigger = false;
	};

	enum class Phase
	{
		Enter,
		Stay,
		Exit
	};

	static std::uint64_t ContactKey(ColliderID a, ColliderID b);
	Collider *Find(ColliderID id) const;
	void Dispatch(const Contact &contact, Phase phase);

	std::unordered_map<ColliderID, Collider *> liveColliders;
	ColliderID nextColliderID = 1;

	// Ongoing contacts from the previous step, keyed by ContactKey.
	std::unordered_map<std::uint64_t, Contact> contacts;

	// Per-step scratch, kept to avoid reallocating every tick.
	BroadphaseGrid grid;
	std::vector<Collider *> stepColliders;
	std::vector<BroadphaseBox> stepBoxes;
};
