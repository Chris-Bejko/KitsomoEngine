#include "EntityManager.h"
#include "Collision/CollisionSystem.h"
#include "BoxCollider.h"
#include "Engine.h"
#include "Sprite.h"
#include "Logger.h"
#include "Rigidbody.h"

void EntityManager::draw()
{
	std::map<int, std::vector<Entity *>> renderBuckets;
	std::vector<Entity *> noRenderOrderEntities;

	// Group entities by RenderOrder
	for (size_t i = 0; i < entities.size(); ++i)
	{
		Entity *entity = entities[i].get();
		if (!entity || entity->IsPendingDestroy() || !entity->IsActiveInHierarchy())
			continue;

		if (entity->HasComponent<Sprite>())
		{
			auto comp = &entity->GetComponent<Sprite>();
			renderBuckets[comp->RenderOrder()].push_back(entity);
		}
		else
		{
			noRenderOrderEntities.push_back(entity);
		}
	}

	// Draw entities by RenderOrder
	for (auto &[order, bucket] : renderBuckets)
	{
		for (auto *entityPtr : bucket)
		{
			if (entityPtr && !entityPtr->IsPendingDestroy())
				entityPtr->Draw();
		}
	}

	// Draw entities with no RenderOrder last
	for (auto *entityPtr : noRenderOrderEntities)
	{
		if (entityPtr && !entityPtr->IsPendingDestroy())
			entityPtr->Draw();
	}
}

void EntityManager::updateEngine(float dt)
{
	ValidateAdded();
	for (size_t i = 0; i < entities.size(); ++i)
	{
		if (!entities[i] || entities[i]->IsPendingDestroy())
			continue;
		entities[i]->UpdateEngine(dt);
	}
	ValidateRemoved();
}
void EntityManager::update(float dt)
{
	ValidateAdded();
	for (size_t i = 0; i < entities.size(); ++i)
	{
		if (!entities[i] || entities[i]->IsPendingDestroy())
			continue;
		if (!entities[i]->IsActiveInHierarchy())
			continue;
		entities[i]->Update(dt);
	}
	ValidateRemoved();
}

void EntityManager::lateUpdate(float dt)
{
	ValidateAdded();
	for (size_t i = 0; i < entities.size(); ++i)
	{
		if (!entities[i] || entities[i]->IsPendingDestroy())
			continue;
		if (!entities[i]->IsActiveInHierarchy())
			continue;
		entities[i]->LateUpdate(dt);
	}
	ValidateRemoved();
}

void EntityManager::fixedUpdate(float fixedDt)
{
	ValidateAdded();
	for (size_t i = 0; i < entities.size(); ++i)
	{
		if (!entities[i] || entities[i]->IsPendingDestroy())
			continue;
		if (!entities[i]->IsActiveInHierarchy())
			continue;
		entities[i]->FixedUpdate(fixedDt);
	}
	ValidateRemoved();
}

void EntityManager::ValidateAdded()
{
	// Keep spawn order (taking from the back reversed it: every save flipped
	// the entity order in the file, and with it draw order within a layer).
	std::vector<std::unique_ptr<Entity>> pending;
	pending.swap(to_add);
	for (auto &entity : pending)
		entities.push_back(std::move(entity));
}

void EntityManager::ValidateRemoved()
{
	for (auto &e : entities)
	{
		if (e && e->IsPendingDestroy())
		{
			e->NotifyDestroy();
			ForgetEntity(e.get());
		}
	}

	entities.erase(std::remove_if(entities.begin(), entities.end(),
								  [](const std::unique_ptr<Entity> &entity)
								  {
									  return !entity || entity->IsPendingDestroy();
								  }),
				   entities.end());
}
size_t EntityManager::GetTotalEntities()
{
	return entities.size();
}

void EntityManager::SetSelectedEntity(Entity *entity)
{
	selectedEntity = entity;
	if (onSelectionChanged)
		onSelectionChanged(entity);
}

void EntityManager::ClearInspector()
{
	for (auto &e : entities)
	{
		e->displayComponents = false;
	}
}

void EntityManager::NotifyAllDestroy()
{
	// Phase 1 of bulk teardown: every OnDestroy() runs while all entities
	// are still alive, so cross-entity unsubscribes are safe regardless of
	// deletion order.
	for (auto &e : entities)
		if (e)
			e->NotifyDestroy();
	for (auto &e : to_add)
		if (e)
			e->NotifyDestroy();
}

void EntityManager::ForgetEntity(Entity *e)
{
	// Everything the manager tracks by raw pointer must let go of an entity
	// before it is deleted.
	if (selectedEntity == e)
		SetSelectedEntity(nullptr);
	if (dragHoveredEntity == e)
		dragHoveredEntity = nullptr;
	// Collision contacts need no cleanup: colliders unregister themselves.
}

void EntityManager::ForgetAll()
{
	SetSelectedEntity(nullptr);
	dragHoveredEntity = nullptr;
	CollisionSystem::get().ClearContacts();
}

void EntityManager::ClearAllEntities()
{
	NotifyAllDestroy();
	ForgetAll();
	entities.clear();
	to_add.clear();
}

void EntityManager::DestroyAllEntities()
{
	NotifyAllDestroy();
	ForgetAll();

	for (auto &e : entities)
	{
		e->transform->ClearHierarchy();
		e->SetParent(nullptr);
		e->GetChildren().clear();
	}
	for (auto &e : entities)
	{
		e->SetParent(nullptr);
		e->transform->SetParent(nullptr);
		e->GetChildren().clear();
	}
	entities.clear();
	to_add.clear();
}

void EntityManager::Collisions()
{
	if (!Engine::get().IsPlaying())
		return;

	CollisionSystem::get().Step(entities);
}
void EntityManager::refresh()
{
}

void EntityManager::RemoveEntityByGUID(const std::string &guid)
{
	for (auto &e : entities)
	{
		if (e && e->GetGUID() == guid)
		{
			e->NotifyDestroy();
			ForgetEntity(e.get());
		}
	}

	entities.erase(
		std::remove_if(entities.begin(), entities.end(),
					   [&guid](const std::unique_ptr<Entity> &e)
					   {
						   return !e || e->GetGUID() == guid;
					   }),
		entities.end());
}
void EntityManager::Awake()
{
	ValidateAdded();
	for (auto &e : entities)
	{
		e->ValidateAddedComponents();
	}
	for (auto &e : entities)
	{
		e->Awake();
	}
	ValidateRemoved();
}

void EntityManager::addEntity(Entity *ent)
{
	ent->SetName(GetUniqueName(ent->GetName().c_str()));
	std::unique_ptr<Entity> uniquePtr{ent};
	to_add.push_back(std::move(uniquePtr));
}

void EntityManager::eraseEntity(Entity *ent)
{
	if (ent)
	{
		ent->Destroy();
	}
}

Entity *EntityManager::cloneEntity(Entity *ent)
{
	return nullptr;
}

std::vector<SerializableEntity> EntityManager::SerializeEntities()
{
	std::vector<SerializableEntity> entitiesSerialized;

	for (auto &e : entities)
	{
		SerializableEntity ser;
		ser.entityName = e->GetName();
		ser.components = e->GetSerializedComponents();
		entitiesSerialized.push_back(ser);
	}

	return entitiesSerialized;
}

std::string EntityManager::GetUniqueName(const std::string &baseName)
{
	std::string cleanBase = baseName.c_str();

	// Strip existing (N) suffix
	auto pos = cleanBase.rfind(" (");
	if (pos != std::string::npos)
	{
		std::string suffix = cleanBase.substr(pos + 2);
		if (!suffix.empty() && suffix.back() == ')')
		{
			suffix.pop_back();
			bool isNumber = !suffix.empty() &&
							std::all_of(suffix.begin(), suffix.end(), ::isdigit);
			if (isNumber)
				cleanBase = cleanBase.substr(0, pos);
		}
	}

	// Check both entities AND to_add
	auto isTaken = [&](const std::string &name)
	{
		for (auto &e : entities)
			if (e->GetName() == name)
				return true;
		for (auto &e : to_add)
			if (e->GetName() == name)
				return true;
		return false;
	};

	if (!isTaken(cleanBase))
		return cleanBase;

	int counter = 1;
	while (true)
	{
		std::string candidate = cleanBase + " (" + std::to_string(counter) + ")";
		if (!isTaken(candidate))
			return candidate;
		counter++;
	}
}
