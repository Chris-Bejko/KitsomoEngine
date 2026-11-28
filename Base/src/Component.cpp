#include "Component.h"

Component::Component() : instanceID(ObjectRegistry::Register(this)) {}

Component::Component(const Component &other)
	: entity(other.entity), m_GUID(other.m_GUID), instanceID(ObjectRegistry::Register(this))
{
}

Component &Component::operator=(const Component &other)
{
	// Copy the data, keep this object's identity.
	entity = other.entity;
	m_GUID = other.m_GUID;
	return *this;
}

Component::~Component()
{
	ObjectRegistry::UnregisterComponent(instanceID);
}
