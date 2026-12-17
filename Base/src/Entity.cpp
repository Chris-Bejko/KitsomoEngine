#include "Entity.h"
#include "ComponentTypeRegistry.h"
#include <vector>
#include "Transform.h"
#include "Sprite.h"
#include "Engine.h"
#include "Rigidbody.h"
#include "CircleCollider.h"
#include "BoxCollider.h"
#include "PolygonCollider.h"
#include "AudioSource.h"
#include "UIRect.h"
#include "UIButton.h"
#include "UIImage.h"
#include "UIText.h"
#include "Canvas.h"
#include "Logger.h"
#include "GUIDGenerator.h"
#include "ComponentRegistry.h"
// #include "Components/BoxCollider.h"
#include <typeinfo>
#include <typeindex>

std::string EntityGUIDOf(const Component *component)
{
	return component && component->entity ? component->entity->GetGUID() : std::string();
}

Entity::Entity(std::string name, std::string guid)
{
	this->transform = this->AddComponent<Transform>(0, 0);
	if (guid.empty())
	{
		this->m_guid = EngineGUID::Generate();
	}
	else
	{
		m_guid = guid;
	}
	isActive = true;
	displayComponents = false;
	SaveAvailableComponents();
	this->entityName = name;
}

void Entity::MissingComponent(const std::string &typeName) const
{
	LOG_ERROR("GetComponent<", typeName, ">() on entity '", entityName, "' (", m_guid,
			  "): the entity has no such component. Check HasComponent<T>() or use TryGetComponent<T>().");
#ifdef _WIN32
	if (IsDebuggerPresent())
		__debugbreak();
#endif
	std::abort();
}

void Entity::NotifyDestroy()
{
	if (destroyNotified)
		return;
	destroyNotified = true;

	for (auto &comp : components)
		if (comp)
			comp->OnDestroy();
	for (auto &comp : to_Add)
		if (comp)
			comp->OnDestroy();
}

Entity::~Entity()
{
	NotifyDestroy();

	// From here on, Handle<Entity>s to this entity read nullptr.
	ObjectRegistry::UnregisterEntity(instanceID);

	if (parent)
	{
		parent->RemoveChild(this);
		parent = nullptr;
	}

	for (Entity *child : children)
	{
		if (child)
		{
			child->parent = nullptr;
			if (child->transform)
				child->transform->SetParent(nullptr);
		}
	}
	children.clear();

	if (transform)
	{
		transform->SetParent(nullptr);
	}

	// Selection, drag-hover and collision-pair cleanup is the EntityManager's
	// job (EntityManager::ForgetEntity), done before it deletes an entity, so
	// destroying an Entity never reaches back into the Engine singleton.
}

std::vector<SerializedComponent> Entity::GetSerializedComponents()
{
	std::vector<SerializedComponent> result;

	for (auto &component : components)
	{
		if (!component)
			continue;

		// Serialize every component the loader can recreate, including ones
		// with no fields (previously dropped on save). Editor-only types such
		// as the old EditorSprite are not registered and are skipped.
		std::string componentName = ComponentTypeName(typeid(*component));

		if (ComponentRegistry::get().GetAll().count(componentName) == 0)
			continue;

		const auto &fields = component->GetSerializedFields();

		SerializedComponent serialized(componentName, component->GetGUID());

		for (const auto &field : fields)
		{
			if (!field)
				continue;

			serialized.AddSerializedField(field->GetName(), field->Serialize());
		}

		result.push_back(std::move(serialized));
	}

	return result;
}

bool Entity::IsActive() const
{
	return isActive;
}

bool Entity::IsActiveInHierarchy() const
{
	const Entity *current = this;
	int depth = 0;
	while (current != nullptr)
	{
		if(++depth > 100)
			return false;
		if (current->isPendingDestroy)
			return false;
		if (!current->isActive)
			return false;
		current = current->GetParent();
	}
	return true;
}

void Entity::Destroy()
{
	isActive = false;
	isPendingDestroy = true;
	Engine::get().QueueDestroy(GetGUID());
}

void Entity::Awake()
{

	ValidateAddedComponents();
	for (auto &comp : components)
	{
		comp->ResolvePointers();
		comp->Awake();
	}
}

void Entity::ValidateAddedComponents()
{
	// Keep the order components were added in. (This used to take them from
	// the back, reversing the order on every load, so every save flipped the
	// component order in the file and update order changed between runs.)
	std::vector<std::unique_ptr<Component>> pending;
	pending.swap(to_Add);
	for (auto &component : pending)
		components.push_back(std::move(component));
}
void Entity::Draw()
{

	for (auto &comp : components)
	{
		comp->draw();
	}
}

void Entity::Update(float dt)
{

	ValidateAddedComponents();
	for (auto &comp : components)
	{
		comp->update(dt);
	}
}

void Entity::LateUpdate(float dt)
{
	ValidateAddedComponents();
	for (auto &comp : components)
	{
		comp->lateUpdate(dt);
	}
}

void Entity::FixedUpdate(float fixedDt)
{
	ValidateAddedComponents();
	for (auto &comp : components)
	{
		comp->fixedUpdate(fixedDt);
	}
}

void Entity::UpdateEngine(float dt)
{
	ValidateAddedComponents();
	for (auto &comp : components)
	{
		comp->updateEngine(dt);
	}
}

template <typename Fn>
static void ForEachComponent(std::vector<std::unique_ptr<Component>> &components, Fn &&fn)
{
	// Index loop: a callback may add components (they go to to_Add, so the
	// vector itself is not resized here, but stay defensive).
	for (size_t i = 0; i < components.size(); ++i)
	{
		if (components[i])
			fn(*components[i]);
	}
}

void Entity::OnCollisionEnter(Collider &other)
{
	ValidateAddedComponents();
	ForEachComponent(components, [&](Component &c) { c.OnCollisionEnter(other); });
}

void Entity::OnTriggerEnter(Collider &other)
{
	ValidateAddedComponents();
	ForEachComponent(components, [&](Component &c) { c.OnTriggerEnter(other); });
}

void Entity::OnTriggerStay(Collider &other)
{
	ValidateAddedComponents();
	ForEachComponent(components, [&](Component &c) { c.OnTriggerStay(other); });
}

void Entity::OnTriggerExit(Collider &other)
{
	ValidateAddedComponents();
	ForEachComponent(components, [&](Component &c) { c.OnTriggerExit(other); });
}

void Entity::OnCollisionStay(Collider &other)
{
	ValidateAddedComponents();
	ForEachComponent(components, [&](Component &c) { c.OnCollisionStay(other); });
}

void Entity::OnCollisionExit(Collider &other)
{
	ValidateAddedComponents();
	ForEachComponent(components, [&](Component &c) { c.OnCollisionExit(other); });
}

std::string Entity::GetName()
{
	if (entityName.empty())
		return "##";
	return entityName;
}

void Entity::SetName(std::string name)
{
	if (name.empty())
		entityName = "##";
	else
		entityName = name;
}

void Entity::SaveAvailableComponents()
{
	availableComponents = ComponentRegistry::get().GetNames();
}
void Entity::RemoveComponent(Component *comp)
{
	if (!comp)
		return;

	if (comp == static_cast<Component *>(transform))
	{
		LOG_WARNING("Cannot remove the Transform from entity '", entityName, "'");
		return;
	}

	auto owns = [comp](const std::unique_ptr<Component> &c) { return c.get() == comp; };
	const bool inComponents = std::any_of(components.begin(), components.end(), owns);
	const bool inToAdd = std::any_of(to_Add.begin(), to_Add.end(), owns);
	if (!inComponents && !inToAdd)
		return;

	comp->OnDestroy();

	const std::type_index type(typeid(*comp));
	const ComponentID id = ComponentTypeRegistry::get().GetIDByType(type);
	const bool occupiesSlot = id != INVALID_COMPONENT_ID && id < maxComponents && componentsList[id] == comp;

	components.erase(std::remove_if(components.begin(), components.end(), owns), components.end());
	to_Add.erase(std::remove_if(to_Add.begin(), to_Add.end(), owns), to_Add.end());

	if (occupiesSlot)
	{
		// For multi-instance types, keep HasComponent/GetComponent pointing at a
		// remaining instance instead of reporting "none".
		Component *replacement = nullptr;
		for (const auto *list : {&components, &to_Add})
			for (auto &c : *list)
				if (!replacement && c && std::type_index(typeid(*c)) == type)
					replacement = c.get();

		componentsList[id] = replacement;
		componentsBitset[id] = replacement != nullptr;
	}
}

// Component factory - create and add component by name
void Entity::AddComponentByName(const std::string &componentName)
{
	if (!ComponentRegistry::get().AddByName(this, componentName))
	{
		LOG_ERROR("Failed to add component (unknown type, duplicate single-instance, or unmet requirements): ", componentName.c_str());
	}
}

// Static metadata map defining which components allow multiple instances
bool Entity::ComponentAllowsMultiple(const std::string &componentName)
{
	return ComponentRegistry::get().IsMultiInstance(componentName);
}

bool Entity::DeletePressed()
{
	return deletePressed;
}

void Entity::SetParent(Entity *newParent)
{
	if (parent)
		parent->RemoveChild(this);

	parent = newParent;

	if (parent)
	{
		parent->AddChild(this);
		// Link transforms
		transform->SetParent(parent->transform);
	}
	else
	{
		transform->SetParent(nullptr);
	}
}

void Entity::AddChild(Entity *child)
{
	children.push_back(child);
}

void Entity::RemoveChild(Entity *child)
{
	children.erase(
		std::remove(children.begin(), children.end(), child),
		children.end());
}
