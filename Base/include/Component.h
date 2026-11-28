#pragma once

#include "Serialization.h"
#include <vector>
#include "SerializedField.h"
#include <memory>
#include "ObjectRegistry.h"
#include "Handle.h"
class Entity;
class Collider;

class Component
{
public:
	// Register / unregister with ObjectRegistry (Handle<T> relies on it). A
	// copy is a new object, so it gets its own instance ID.
	Component();
	Component(const Component &other);
	Component &operator=(const Component &other);
	virtual ~Component();

	// Never reused; see ObjectRegistry.h / Handle.h.
	InstanceID GetInstanceID() const { return instanceID; }

	Entity *entity = nullptr;

	virtual bool Init() { return true; }

	virtual void Awake() {}

	// Called once before the component is deleted, while every other entity in
	// the batch being destroyed (e.g. the whole scene on Reset) is still alive.
	// Unsubscribe from other objects here, NOT in the destructor: by destructor
	// time the objects you point at may already be freed.
	virtual void OnDestroy() {}

	virtual void draw() {}
	virtual void update(float dt) {}

	// Called after every entity's update() this frame. For things that
	// follow other objects (cameras): by now everything has moved, so they
	// see this frame's positions whatever order the entities are in.
	virtual void lateUpdate(float dt) {}

	// Physics tick: called at a fixed rate (Engine::GetFixedDeltaTime(), 60 Hz)
	// zero or more times per frame, before update(). Put anything that must be
	// frame-rate independent here (forces, velocities, physics movement).
	virtual void fixedUpdate(float fixedDt) {}
	virtual void updateEngine(float dt) {}
	virtual const std::vector<std::unique_ptr<SerializedField>> &
	GetSerializedFields() const
	{
		static const std::vector<std::unique_ptr<SerializedField>> empty;
		return empty;
	}

	virtual void OnCollisionEnter(Collider &other) {}
	virtual void OnCollisionStay(Collider &other) {}
	virtual void OnCollisionExit(Collider &other) {}
	virtual void OnTriggerEnter(Collider &other) {}
	virtual void OnTriggerExit(Collider &other) {}
	virtual void OnTriggerStay(Collider &other) {}
	virtual void ResolvePointers() {}
	void SetGUID(std::string guid) { m_GUID = guid; }
	std::string GetGUID() const { return m_GUID; }

private:
	std::string m_GUID;
	InstanceID instanceID = kNoInstance;
};