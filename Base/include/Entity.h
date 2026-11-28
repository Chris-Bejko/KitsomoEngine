#pragma once

#include "ECS.h"
#include <algorithm>
#include <vector>
#include <memory>
#include <regex>
#include "Component.h"
#include <filesystem>
#include <iostream>
#include "Collision/Collider.h"
#include "GUIDGenerator.h"
#include "Logger.h"
#include "ComponentTypeRegistry.h"
#include <typeinfo>
class Transform;
class Collider;
class SerializableComponent;

class Entity
{
public:
	bool displayComponents;
	Transform *transform;
	Entity(std::string name, std::string guid = "");

	virtual ~Entity();
	// An entity is an identity (GUID, instance ID, owned components): not copyable.
	Entity(const Entity &) = delete;
	Entity &operator=(const Entity &) = delete;

	// Adds a component and returns it, or nullptr if the type is not
	// registered or its Init() fails (nothing is added in that case).
	template <typename T, typename... TArgs>
	inline T *AddComponent(TArgs &&...args)
	{
		return AddComponent<T>(FromGUID(""), std::forward<TArgs>(args)...);
	}

	// Same, but restores a serialized component GUID (empty = generate one).
	template <typename T, typename... TArgs>
	inline T *AddComponent(FromGUID guidTag, TArgs &&...args)
	{
		const ComponentID id = getComponentTypeID<T>();

		if (id == INVALID_COMPONENT_ID || id >= maxComponents)
		{
			LOG_ERROR("AddComponent: type is not registered (or exceeds the ECS limit): ", ComponentTypeName(typeid(T)));
			return nullptr;
		}

		auto owned = std::make_unique<T>(std::forward<TArgs>(args)...);
		T *comp = owned.get();

		comp->entity = this;
		comp->SetGUID(guidTag.guid.empty() ? EngineGUID::Generate() : guidTag.guid);

		to_Add.push_back(std::move(owned));

		if (!comp->Init())
		{
			// Init() may itself add components, so erase by pointer, not pop_back.
			LOG_ERROR("AddComponent: Init() failed for ", ComponentTypeName(typeid(T)));
			to_Add.erase(std::remove_if(to_Add.begin(), to_Add.end(),
										 [comp](const std::unique_ptr<Component> &c) { return c.get() == comp; }),
						 to_Add.end());
			return nullptr;
		}

		componentsList[id] = comp;
		componentsBitset[id] = true;

		return comp;
	}

	// The component of type T, or nullptr if the entity has none.
	template <typename T>
	inline T *TryGetComponent() const
	{
		const ComponentID id = getComponentTypeID<T>();

		if (id == INVALID_COMPONENT_ID || id >= maxComponents)
			return nullptr;

		return static_cast<T *>(componentsList[id]);
	}

	// The component of type T. The entity MUST have it: check HasComponent<T>()
	// or use TryGetComponent<T>() when it is optional. A missing component is a
	// programming error and stops the engine with a message naming the type.
	template <typename T>
	inline T &GetComponent() const
	{
		if (T *comp = TryGetComponent<T>())
			return *comp;

		MissingComponent(ComponentTypeName(typeid(T)));
	}

	template <typename T>
	inline bool HasComponent() const
	{
		return TryGetComponent<T>() != nullptr;
	}

	// Component of type T with the given GUID, or nullptr.
	template <typename T>
	inline T *TryGetComponent(const std::string &guid) const
	{
		for (const auto *list : {&components, &to_Add})
		{
			for (auto &comp : *list)
			{
				if (comp && comp->GetGUID() == guid)
				{
					if (T *casted = dynamic_cast<T *>(comp.get()))
						return casted;
				}
			}
		}
		return nullptr;
	}

	template <typename T>
	inline bool HasComponent(const std::string &guid) const
	{
		return TryGetComponent<T>(guid) != nullptr;
	}

	template <typename T>
	inline T &GetComponent(const std::string &guid) const
	{
		if (T *comp = TryGetComponent<T>(guid))
			return *comp;

		MissingComponent(ComponentTypeName(typeid(T)) + " (GUID " + guid + ")");
	}
	template <typename T>
	inline bool HasComponentOfType() const
	{
		for (auto &comp : components)
		{
			if (dynamic_cast<T *>(comp.get()) != nullptr)
				return true;
		}
		return false;
	}

	template <typename T>
	inline T *GetComponentOfType() const
	{
		for (auto &comp : components)
		{
			T *casted = dynamic_cast<T *>(comp.get());
			if (casted != nullptr)
				return casted;
		}
		return nullptr;
	}

	void RemoveComponent(Component *comp);

	void Awake();

	bool IsActive() const;

	bool IsActiveInHierarchy() const;
	void SetActive(bool active) { isActive = active; }

	bool IsPendingDestroy() const { return isPendingDestroy; }

	void SetPendingDestroy(bool flag) { isPendingDestroy = flag; }

	void Destroy();

	void ValidateAddedComponents();

	void Draw();

	void Update(float dt);
	void LateUpdate(float dt);

	void UpdateEngine(float dt);

	void FixedUpdate(float fixedDt);

	// Calls OnDestroy() on every component exactly once. Bulk teardown calls
	// this on all entities before deleting any; the destructor calls it as a
	// fallback for single deletions.
	void NotifyDestroy();

	void OnCollisionEnter(Collider &other);

	void OnTriggerEnter(Collider &other);

	void OnTriggerStay(Collider &other);

	void OnTriggerExit(Collider &other);

	void OnCollisionStay(Collider &other);

	void OnCollisionExit(Collider &other);

	std::string GetName();

	void SetName(std::string name);

	void SaveAvailableComponents();

	std::vector<SerializedComponent> GetSerializedComponents();
	bool DeletePressed();

	// Component factory - add component by name string
	void AddComponentByName(const std::string &componentName);

	// Check if a component type allows multiple instances
	static bool ComponentAllowsMultiple(const std::string &componentName);

	// Initialize all components with their serialized field data
	void InitializeComponentFields(const std::vector<SerializableComponent> &serializedComps);

	const std::vector<std::unique_ptr<Component>> &GetComponents() { return components; }
	const std::vector<std::unique_ptr<Component>> &GetUnvalidatedComponents() { return to_Add; }
	void SetParent(Entity *newParent);
	void AddChild(Entity *child);
	void RemoveChild(Entity *child);
	bool HasParent() { return parent != nullptr; }
	std::vector<Entity *> &GetChildren() { return children; }
	Entity *GetParent() { return parent; }
	const Entity *GetParent() const { return parent; }

	std::string GetGUID() { return m_guid; }
	// Never reused; see ObjectRegistry.h / Handle.h.
	InstanceID GetInstanceID() const { return instanceID; }
	void SetGUID(std::string guid)
	{
		if (guid.empty())
			return;
		m_guid = guid;
	}

	void ForceNullParent() { parent = nullptr; }
	std::vector<std::string> GetAvailableComponents() { return availableComponents; }
private:
	// Logs which component was missing on which entity, breaks into the
	// debugger if attached, then aborts. Never returns.
	[[noreturn]] void MissingComponent(const std::string &typeName) const;

	bool isActive = true;

	bool isPendingDestroy = false;
	bool destroyNotified = false;
	bool deletePressed = false;

	std::vector<std::string> availableComponents;
	bool addingNewComp = false;
	ComponentList componentsList;
	ComponentBitset componentsBitset;

	std::string entityName;

	std::vector<std::unique_ptr<Component>> components;
	std::vector<std::unique_ptr<Component>> to_Add;

	Entity *parent = nullptr;
	std::vector<Entity *> children;
	std::string m_guid;
	InstanceID instanceID = ObjectRegistry::Register(this);
};