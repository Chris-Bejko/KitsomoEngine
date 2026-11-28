#pragma once

#include "ECS.h"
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

	template <typename T, typename... TArgs>
	inline T& AddComponent(TArgs&&... args)
	{
		T* comp =
			new T(std::forward<TArgs>(args)...);

		std::unique_ptr<Component> uptr{ comp };

		to_Add.emplace_back(
			std::move(uptr)
		);

		comp->entity = this;

		comp->SetGUID(
			EngineGUID::Generate()
		);


		if (comp->Init())
		{
			const ComponentID id =
				getComponentTypeID<T>();

			// ----------------------------------------------------
			// IMPORTANT:
			// Never index componentsList with INVALID_COMPONENT_ID
			// ----------------------------------------------------

			if (id == INVALID_COMPONENT_ID)
			{
				LOG_ERROR(
					"Component has no registered ID: ",
					typeid(T).name()
				);

				return *static_cast<T*>(nullptr);
			}


			if (id >= maxComponents)
			{
				LOG_ERROR(
					"Component ID exceeds ECS limit: ",
					id
				);

				return *static_cast<T*>(nullptr);
			}


			componentsList[id] =
				comp;

			componentsBitset[id] =
				true;

			return *comp;
		}


		return *static_cast<T*>(nullptr);
	}

	template <typename T, typename... TArgs>
	inline T& AddComponent(
		FromGUID guidTag,
		TArgs&&... args)
	{
		T* comp =
			new T(std::forward<TArgs>(args)...);

		std::unique_ptr<Component> uptr{ comp };

		to_Add.emplace_back(
			std::move(uptr)
		);

		comp->entity = this;

		std::string componentGuid =
			guidTag.guid.empty()
				? EngineGUID::Generate()
				: guidTag.guid;

		comp->SetGUID(componentGuid);

		if (comp->Init())
		{

			const ComponentID id = getComponentTypeID<T>();

			if (id == INVALID_COMPONENT_ID)
			{
				LOG_ERROR("Component has no registered ID: ", typeid(T).name());

				return *static_cast<T*>(nullptr);
			}


			if (id >= maxComponents)
			{
				LOG_ERROR("Component ID exceeds ECS limit: ", id);

				return *static_cast<T*>(nullptr);
			}


			componentsList[id] = comp;

			componentsBitset[id] = true;

			return *comp;
		}


		return *static_cast<T*>(nullptr);
	}
	template <typename T>
	inline T& GetComponent() const
	{
		const ComponentID id =
			getComponentTypeID<T>();

		if (id == INVALID_COMPONENT_ID || id >= maxComponents)
		{
			LOG_ERROR("Attempted to GetComponent with invalid ID");

			return *static_cast<T*>(nullptr);
		}

		Component* ptr =
			componentsList[id];

		if (ptr == nullptr)
		{
			LOG_ERROR(
				"GetComponent: component does not exist"
			);

			return *static_cast<T*>(nullptr);
		}

		return *static_cast<T*>(ptr);
	}
	template <typename T>
	inline bool HasComponent() const
	{
		const ComponentID id = getComponentTypeID<T>();

		if (id == INVALID_COMPONENT_ID)
		{
			return false;
		}

		return componentsBitset[id];
	}
	template <typename T>
	inline bool HasComponent(const std::string &guid) const
	{
		for (auto &comp : components)
		{
			if (comp->GetGUID() == guid)
			{
				T *casted = dynamic_cast<T *>(comp.get());
				if (casted)
					return true;
			}
		}
		return false;
	}

	template <typename T>
	inline T &GetComponent(const std::string &guid) const
	{
		for (auto &comp : components)
		{
			if (comp->GetGUID() == guid)
			{
				T *casted = dynamic_cast<T *>(comp.get());
				if (casted)
					return *casted;
			}
		}
		// fallback to normal get if not found by GUID
		LOG_WARNING("Component with GUID ", guid.c_str(), " not found, falling back to type search");
		return GetComponent<T>();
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

	void UpdateEngine(float dt);

	// Calls OnDestroy() on every component exactly once. Bulk teardown calls
	// this on all entities before deleting any; the destructor calls it as a
	// fallback for single deletions.
	void NotifyDestroy();

	void OnCollisionEnter(Collider &other);

	void OnTriggerEnter(Collider &other);

	void OnTriggerStay(Collider &other);

	void OnTriggerExit(Collider &other);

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
	void SetGUID(std::string guid)
	{
		if (guid.empty())
			return;
		m_guid = guid;
	}

	void ForceNullParent() { parent = nullptr; }
	std::vector<std::string> GetAvailableComponents() { return availableComponents; }
private:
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
};