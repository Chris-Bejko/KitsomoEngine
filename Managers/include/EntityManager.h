#pragma once

#include <vector>
#include <memory>
#include "Entity.h"
#include <set>

class SerializableEntity;

class EntityManager
{
public:
	EntityManager() = default;
	~EntityManager() = default;

	void draw();
	void updateEngine(float dt);
	void update(float dt);
	void fixedUpdate(float fixedDt);
	void refresh();
	void Awake();
	void Collisions();

	void ValidateAdded();

	void ValidateRemoved();

	void addEntity(Entity *ent);
	void eraseEntity(Entity *ent);

	Entity *cloneEntity(Entity *ent);

	std::vector<SerializableEntity> SerializeEntities();

	std::size_t GetTotalEntities();

	std::vector<std::vector<std::string>> GetActiveCollisions();

	void AddColliders(std::vector<std::string> &Colliders);

	void RemoveActiveCollision(std::vector<std::string> it);

	void ClearInspector();

	void DestroyAllEntities();
	void RemoveCollisionPairsForEntity(Entity *e);

	bool IsInColliderEditMode();
	bool cmp(std::pair<Entity *, int> &a,
			 std::pair<Entity *, int> &b)
	{
		return a.second < b.second;
	}
	Entity *GetSelectedEntity() { return selectedEntity; }
	void SetSelectedEntity(Entity *entity);

	std::string GetUniqueName(const std::string &baseName);
	std::vector<std::unique_ptr<Entity>> &GetEntities() { return entities; }
	std::vector<std::unique_ptr<Entity>> &GetUnvalidatedEntities() { return to_add; }
	Entity *GetDragHoveredEntity() { return dragHoveredEntity; }
	void SetDragHoveredEntity(Entity *entity) { dragHoveredEntity = entity; }
	void RemoveEntityByGUID(const std::string &guid);
	void ClearAllEntities();
	void NotifyAllDestroy();
private:
	// Drop the manager's raw-pointer references (selection, drag hover,
	// collision pairs) to an entity about to be deleted.
	void ForgetEntity(Entity *e);
	void ForgetAll();

	// Track active collision pairs to ensure OnTriggerEnter/Stay/Exit called correctly
	std::set<std::pair<Collider *, Collider *>> activeCollisionPairs;

private:
	std::vector<std::unique_ptr<Entity>> entities;
	std::vector<std::unique_ptr<Entity>> to_add;

	std::vector<std::vector<std::string>> activeCollisions;
	Entity *selectedEntity = nullptr;
	Entity *dragHoveredEntity = nullptr;
};