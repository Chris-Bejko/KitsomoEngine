#include "Engine.h"
#include <iostream>
#include "SystemManager.h"
#include "Serialization.h"
#include "Transform.h"
#include "ComponentRegistry.h"
#include <cassert>
#include <fstream>
#include "Timedelta.h"
#include "Logger.h"
#include "ProjectModuleLoader.h"
#include "UI/UIEventSystem.h"
#include "AssetManager.h"
#include "GUIDGenerator.h"
#include "nlohmann/json.hpp"
#include "PlayerPrefs.h"
#include "SceneManager.h"
#include "Sprite.h"
#include "EventSystem.h"
#include "GUIDRemap.h"
#include "SceneFormat.h"
#include <unordered_map>
#include <algorithm>
#include <cmath>

using json = nlohmann::json;

// One entity as scene/prefab JSON (shared by Save and SavePrefab).
static json EntityToJson(Entity &entity, const std::string &parentGUID);

Engine::Engine() = default;

Engine::~Engine()
{
	// Engine is a function-local static constructed first, so it is destroyed
	// LAST at exit: after Logger, ConsoleManager, the registries, etc. Tearing
	// entities or the scripts DLL down here would touch already-destroyed
	// objects, so if Shutdown() was never called, deliberately leak instead.
	if (!isShutDown)
	{
		(void)manager.release();
		(void)window.release();
		(void)projectModuleLoader.release();
	}
}

Engine &Engine::get()
{
	static Engine instance;
	return instance;
}

void Engine::Quit()
{
	isRunning = false;
}

void Engine::InitCore(const std::string &windowTitle, unsigned frameLimit, bool visible)
{
	window = std::make_unique<sf::RenderWindow>(sf::VideoMode(SCREEN_WIDTH, SCREEN_HEIGHT), windowTitle,
												visible ? sf::Style::Default : sf::Style::None);
	window->setVisible(visible);
	window->setFramerateLimit(frameLimit);

	SystemsManager::get().AddSystem(std::make_unique<InputSystem>());
	manager = std::make_unique<EntityManager>();
	projectModuleLoader = std::make_unique<ProjectModuleLoader>();
	SceneManager::get().Init();
	AssetManager::get().loadFont("dmPrison", "Assets/fonts/Domestic Prison.ttf");
	// (Only the editor used to load these, so the exported game lost saved
	// data such as high scores on every launch.)
	PlayerPrefs::get().Load();
	RegisterComponents();
	isRunning = true;
}

void Engine::InitHeadless()
{
	InitCore("Kitsomo (headless)", 0, /*visible=*/false);
}

void Engine::PollEvents(const std::function<void(const sf::Event &)> &onEvent)
{
	sf::Event event;
	while (window->pollEvent(event))
	{
		if (event.type == sf::Event::Closed)
			Quit();
		if (onEvent)
			onEvent(event);
	}
}

sf::Time Engine::TickClock()
{
	sf::Time elapsed = deltaClock.restart();
	if (elapsed.asSeconds() <= 0.f)
		elapsed = sf::seconds(1.f / 60.f);
	dt = elapsed.asSeconds();
	Timedelta::deltaTime = dt;
	return elapsed;
}

void Engine::DrawWorld()
{
	manager->draw();
}

void Engine::BeginPlay()
{
	manager->Awake();
	ResetFixedTimestep();
	playing = true;
}

void Engine::Shutdown()
{
	if (isShutDown)
		return;
	isShutDown = true;
	isRunning = false;

	LOG_INFO("Shutting down");

	// 1. Stop the watcher thread before anything it might trigger goes away.
	if (projectModuleLoader)
		projectModuleLoader->StopWatching();

	// 2. Destroy every entity (OnDestroy runs for all of them first). Must
	//    happen before the scripts DLL unloads: project components' code and
	//    vtables live in it. (EditorApp::Shutdown drops editor state first.)
	UIEventSystem::get().Clear();
	destroyQueue.clear();
	if (manager)
		manager->DestroyAllEntities();

	// 3. Unload the scripts DLL (unregistering its components first, so no
	//    descriptor keeps a pointer into unloaded code).
	ComponentRegistry::get().UnregisterProjectComponents();
	componentRegistry.clear();
	if (projectModuleLoader)
		projectModuleLoader->UnloadProjectModule();
	projectModuleLoader.reset();

	// 4. GPU resources while the GL context (the window) still exists.
	AssetManager::get().clean();

	// 5. The editor console is a static that may be destroyed before late log
	//    calls; stop forwarding to it.
	Logger::get().SetCallback(nullptr);

	// 6. Window last.
	if (window)
	{
		window->close();
		window.reset();
	}
	manager.reset();
}

void Engine::UpdateRuntime()
{
	if (!isRunning || manager == nullptr)
		return;

	TickClock();
	StepGameplay(dt);
	ProcessDestroyQueue();
	SystemsManager::get().Update();
	UIEventSystem::get().Update();
}

void Engine::StepGameplay(float frameDt)
{
	const int steps = fixedTimestep.Advance(frameDt);
	const float fixedDt = fixedTimestep.GetStep();

	for (int i = 0; i < steps; ++i)
	{
		manager->fixedUpdate(fixedDt);
		manager->Collisions();
	}

	manager->update(frameDt);
}

void Engine::SetFixedDeltaTime(float seconds)
{
	if (seconds <= 0.f)
	{
		LOG_WARNING("SetFixedDeltaTime: must be > 0, got ", seconds);
		return;
	}
	fixedTimestep.SetStep(seconds);
}

void Engine::QueueDestroy(const std::string &guid)
{
	// Find entity
	Entity *e = nullptr;
	for (auto &ent : manager->GetEntities())
	{
		if (ent->GetGUID() == guid)
		{
			e = ent.get();
			break;
		}
	}
	if (!e)
		return;

	// Mark this entity
	e->SetPendingDestroy(true);
	destroyQueue.push_back(guid);

	// Also queue all children recursively
	QueueDestroyChildren(e);
}

void Engine::QueueDestroyChildren(Entity *e)
{
	for (auto *child : e->GetChildren())
	{
		if (!child || child->IsPendingDestroy())
			continue;
		child->SetPendingDestroy(true);
		destroyQueue.push_back(child->GetGUID());
		QueueDestroyChildren(child); // recurse
	}
}

bool Engine::IsRunning()
{
	return isRunning;
}

sf::RenderWindow &Engine::GetWindow()
{
	return *window;
}

void Engine::Draw(Sprite *sprite)
{
	if (window == nullptr || sprite == nullptr)
		return;

	const sf::Sprite sfmlSprite = sprite->GetSprite();

	if (!sfmlSprite.getTexture())
		return;

	window->draw(sfmlSprite);
}

EntityManager *Engine::GetManager()
{
	return manager.get();
}

void Engine::PrepareForProjectModuleUnload()
{
	// Destroy every entity: their vtables live in the DLL about to be
	// unloaded. (ClearAllEntities also drops the selection.)
	UIEventSystem::get().Clear();
	destroyQueue.clear();
	manager->ClearAllEntities();
}

std::vector<SerializedEntity> Engine::SnapshotScene()
{
	// Same data Save() writes to disk, kept in memory.
	std::vector<SerializedEntity> snapshot;

	for (auto &e : manager->GetEntities())
	{
		if (!e || e->IsPendingDestroy())
			continue;

		SerializedEntity serialized(e->GetName(), e->GetGUID());
		serialized.SetParentGUID(e->HasParent() ? e->GetParent()->GetGUID() : "");

		for (auto &component : e->GetSerializedComponents())
			serialized.AddComponent(std::move(component));

		snapshot.push_back(std::move(serialized));
	}

	return snapshot;
}
void Engine::SetView(sf::View &view)
{
	window->setView(view);
}

sf::FloatRect Engine::GetView()
{
	sf::FloatRect rt;
	sf::View view(window->getView());
	rt.left = view.getCenter().x - view.getSize().x / 2.f;
	rt.top = view.getCenter().y - view.getSize().y / 2.f;
	rt.width = view.getSize().x;
	rt.height = view.getSize().y;

	return rt;
}

void Engine::Spawn(Entity *entity)
{
	manager->addEntity(entity);
}

size_t Engine::GetTotalEntities()
{
	return manager->GetTotalEntities();
}

void Engine::Save(const std::string &filename)
{
	if (!SceneManager::get().HasProjectRoot())
	{
		LOG_WARNING("Cannot save without a loaded project");
		return;
	}

	if (!saveBlockedReason.empty())
	{
		LOG_WARNING("Cannot save: ", saveBlockedReason);
		return;
	}

	std::filesystem::path path = SceneManager::get().ResolveProjectPath(filename);

	std::filesystem::create_directories(path.parent_path());

	json root = json::array();

	for (auto &e : manager->GetEntities())
	{
		if (e)
			root.push_back(EntityToJson(*e, e->HasParent() ? e->GetParent()->GetGUID() : ""));
	}

	std::ofstream file(path);

	if (!file.is_open())
	{
		LOG_ERROR("Failed to open scene for saving: ", path.string().c_str());
		return;
	}

	file << SceneFormat::Wrap(std::move(root)).dump(2);
	file.close();

	LOG_INFO("Saved: ", path.string().c_str());
}

bool Engine::Load(std::string fileName)
{
	if (!SceneManager::get().HasProjectRoot())
	{
		LOG_WARNING(
			"Cannot load scene without a loaded project");

		return false;
	}

	if (fileName.empty())
	{
		return true;
	}

	// ------------------------------------------------------------
	// Scene files live under Assets/Scenes
	// ------------------------------------------------------------
	// Accept "MainNew" or a path ending in .scene. (This used to append
	// ".scene" whenever the game was playing, so a scene switch during editor
	// play mode tried to open "MainNew.scene.scene".)
	if (std::filesystem::path(fileName).extension() != ".scene")
		fileName += ".scene";
	std::filesystem::path path =
		SceneManager::get().GetSceneDirectory() /
		fileName;

	LOG_INFO(
		"Loading file: ",
		path.string().c_str());

	if (!std::filesystem::exists(path))
	{
		LOG_ERROR(
			"Scene file does not exist: ",
			path.string().c_str());

		this->loading = false;
		return false;
	}

	this->loading = true;

	auto entities = ParseFile(path.string());

	if (entities.empty())
	{
		this->loading = false;

		LOG_ERROR(
			"Scene contains no entities or failed to parse: ",
			path.string().c_str());

		return false;
	}

	manager->SetSelectedEntity(nullptr);

	std::vector<Entity *> created = SpawnEntities(entities);

	// A scene loaded while the game runs (a game switching scenes) starts
	// running immediately, like one loaded before Play.
	// (Load used to force currentState = Running here, which kicked play mode
	// into the editor state while still simulating.)
	if (playing)
	{
		for (Entity *e : created)
			e->Awake();
	}

	openProject = fileName;

	this->loading = false;

	return true;
}
bool Engine::LoadPrefab(std::string prefabName)
{
	if (!SceneManager::get().HasProjectRoot())
	{
		LOG_WARNING("Cannot load prefab without a loaded project");
		return false;
	}

	std::filesystem::path path = SceneManager::get().ResolveProjectPath("Assets/Prefabs/" + prefabName + ".prefab");
	LOG_INFO("Loading prefab: ", path.string().c_str());

	auto entities = ParseFile(path.string());
	if (entities.empty())
	{
		LOG_WARNING("Prefab not found: ", path.string().c_str());
		return false;
	}

	// Fresh GUIDs per instance (addEntity already makes names unique).
	RemapGUIDs(entities);

	SpawnEntities(entities);
	return true;
}

Entity *Engine::SpawnPrefab(const Prefab &prefab, Vector2F position)
{
	if (!prefab.HasPath())
	{
		LOG_WARNING("Cannot spawn prefab: Prefab asset reference has no path");
		return nullptr;
	}

	return SpawnPrefab(prefab.GetPath(), position);
}

Entity *Engine::SpawnPrefab(const std::string &prefabName, Vector2F position)
{
	if (!SceneManager::get().HasProjectRoot())
	{
		LOG_WARNING("Cannot spawn prefab without a loaded project");
		return nullptr;
	}

	if (prefabName.empty())
	{
		LOG_WARNING("Cannot spawn prefab with empty name/path");
		return nullptr;
	}

	std::filesystem::path path(prefabName);
	if (!path.is_absolute())
	{
		if (prefabName.find("Assets") == 0 || path.extension() == ".prefab")
		{
			path = SceneManager::get().ResolveProjectPath(prefabName);
		}
		else
		{
			path = SceneManager::get().ResolveProjectPath("Assets/Prefabs/" + prefabName + ".prefab");
		}
	}

	if (!std::filesystem::exists(path))
	{
		std::filesystem::path fallback = SceneManager::get().ResolveProjectPath("Assets/Prefabs/" + std::filesystem::path(prefabName).filename().string());
		if (fallback.extension() != ".prefab")
			fallback += ".prefab";

		if (std::filesystem::exists(fallback))
			path = fallback;
	}

	auto entities = ParseFile(path.string());

	if (entities.empty())
	{
		LOG_WARNING("Prefab not found: ", path.string().c_str());

		return nullptr;
	}

	// Every instance needs its own entity/component GUIDs; references between
	// the prefab's own entities are rewritten to match.
	RemapGUIDs(entities);

	std::vector<Entity *> created = SpawnEntities(entities);

	// The root is the entity whose parent is not part of the prefab.
	Entity *root = nullptr;
	for (Entity *ent : created)
	{
		if (!ent->HasParent() || std::find(created.begin(), created.end(), ent->GetParent()) == created.end())
		{
			root = ent;
			break;
		}
	}

	if (!root)
	{
		LOG_WARNING("Prefab has no root entity: ", path.string().c_str());
		return nullptr;
	}

	root->transform->position = position;

	// Awake is gameplay: only while the game runs. (In edit mode this used to
	// run scripts when a prefab was dragged into the scene, e.g. Player's
	// Awake spawned an extra entity, and then Play ran Awake a second time.)
	if (IsPlaying())
	{
		for (Entity *ent : created)
			ent->Awake();
	}

	LOG_INFO("Spawned prefab with name '", root->GetName().c_str(), "' at ", position.x, ", ", position.y);

	return root;
}

void Engine::RegisterComponents()
{
	componentRegistry.clear();
	for (const auto &entry : ComponentRegistry::get().GetAll())
	{
		LOG_INFO("Registering component: ", entry.first.c_str());
		componentRegistry[entry.first] = entry.second.factory;
	}
}

bool Engine::OpenProject(const std::string &projectPath)
{
	LOG_INFO(
		"OPEN PROJECT 1: BEGIN: ",
		projectPath);

	if (!projectModuleLoader)
	{
		LOG_ERROR(
			"OPEN PROJECT ERROR: projectModuleLoader is null");

		return false;
	}

	// ------------------------------------------------------------
	// Unload currently loaded project module
	// ------------------------------------------------------------
	if (projectModuleLoader->HasLoadedModule())
	{
		LOG_INFO(
			"OPEN PROJECT 2: Existing project module detected");

		projectModuleLoader->StopWatching();

		if (manager != nullptr)
		{
			LOG_INFO(
				"OPEN PROJECT 3: Destroying existing entities");

			manager->DestroyAllEntities();
		}

		LOG_INFO(
			"OPEN PROJECT 4: Unregistering old project components");

		ComponentRegistry::get()
			.UnregisterProjectComponents();

		LOG_INFO(
			"OPEN PROJECT 5: Unloading old project DLL");

		projectModuleLoader->UnloadProjectModule();

		LOG_INFO(
			"OPEN PROJECT 6: Re-registering engine components");

		RegisterComponents();
	}
	else
	{
		LOG_INFO(
			"OPEN PROJECT 2: No existing project module");
	}

	// ------------------------------------------------------------
	// Open project through SceneManager
	// ------------------------------------------------------------
	LOG_INFO(
		"OPEN PROJECT 7: Calling SceneManager::OpenProject");

	if (!SceneManager::get().OpenProject(projectPath))
	{
		LOG_ERROR(
			"OPEN PROJECT ERROR: SceneManager::OpenProject FAILED");

		EventSystem::get().Fire(ProjectLoadFailedEvent{});
		return false;
	}

	LOG_INFO(
		"OPEN PROJECT 8: SceneManager project opened");

	const auto projectRoot =
		SceneManager::get().GetProjectRootPath();

	LOG_INFO(
		"OPEN PROJECT 9: Resolved project root: ",
		projectRoot.string());

	// ------------------------------------------------------------
	// Load project module
	//
	// Editor:
	//     Build + load GameScripts
	//
	// Runtime:
	//     Load already compiled GameScripts.dll
	// ------------------------------------------------------------
	bool moduleLoaded = false;

	if (IsEditorApp())
	{
		LOG_INFO(
			"OPEN PROJECT 10: Editor mode - building project DLL");

		moduleLoaded =
			projectModuleLoader->LoadProjectModule(
				projectRoot);

		if (!moduleLoaded)
		{
			LOG_ERROR(
				"OPEN PROJECT ERROR: LoadProjectModule FAILED");

			EventSystem::get().Fire(ProjectLoadFailedEvent{});
			return false;
		}

		LOG_INFO(
			"OPEN PROJECT 11: Project DLL built and loaded");
	}
	else
	{
		LOG_INFO(
			"OPEN PROJECT 10: Runtime mode - loading existing DLL");

		moduleLoaded =
			projectModuleLoader->LoadCompiledProjectModule(
				projectRoot);

		if (!moduleLoaded)
		{
			LOG_ERROR(
				"OPEN PROJECT ERROR: LoadCompiledProjectModule FAILED");

			EventSystem::get().Fire(ProjectLoadFailedEvent{});
			return false;
		}

		LOG_INFO(
			"OPEN PROJECT 11: Existing project DLL loaded");
	}

	// ------------------------------------------------------------
	// Register components exposed by project DLL
	// ------------------------------------------------------------
	LOG_INFO(
		"OPEN PROJECT 12: Calling RegisterComponents");

	RegisterComponents();

	LOG_INFO(
		"OPEN PROJECT 13: RegisterComponents finished");

	// The editor then starts the script watcher and opens a scene
	// (EditorApp::OpenProject); the runtime loads its startup scene.

	LOG_INFO(
		"OPEN PROJECT 18: SUCCESS");

	EventSystem::get().Fire(ProjectLoadSuccessEvent{});

	return true;
}

static json EntityToJson(Entity &entity, const std::string &parentGUID)
{
	json entityJson;

	entityJson["name"] = entity.GetName();
	entityJson["guid"] = entity.GetGUID();
	entityJson["parent"] = parentGUID;

	json componentsJson = json::array();

	for (auto &comp : entity.GetSerializedComponents())
	{
		json compJson;

		compJson["type"] = comp.GetType();
		compJson["guid"] = comp.GetGUID();

		json fieldsJson = json::object();

		for (const auto &field : comp.GetFields())
			fieldsJson[field.first] = field.second;

		compJson["fields"] = fieldsJson;
		componentsJson.push_back(compJson);
	}

	entityJson["components"] = componentsJson;
	return entityJson;
}

void Engine::SavePrefab(Entity *entity)
{
	if (!entity)
		return;

	if (!SceneManager::get().HasProjectRoot())
	{
		LOG_WARNING("Cannot save prefab without a loaded project");
		return;
	}

	// Root first (with no parent, so it can be spawned anywhere), then every
	// descendant. Previously only the root was saved and children were lost.
	json root = json::array();

	std::function<void(Entity &, const std::string &)> write = [&](Entity &e, const std::string &parentGUID)
	{
		root.push_back(EntityToJson(e, parentGUID));
		for (Entity *child : e.GetChildren())
			if (child && !child->IsPendingDestroy())
				write(*child, e.GetGUID());
	};
	write(*entity, "");

	std::filesystem::path path = SceneManager::get().GetPrefabDirectory() / (entity->GetName() + ".prefab");

	std::filesystem::create_directories(path.parent_path());

	std::ofstream file(path);

	if (!file.is_open())
	{
		LOG_ERROR("Failed to save prefab: ", path.string().c_str());
		return;
	}

	file << SceneFormat::Wrap(std::move(root)).dump(2);
	file.close();

	LOG_INFO("Saved prefab: ", path.string().c_str());
}

void Engine::ProcessDestroyQueue()
{
	// Phase 1: OnDestroy for the whole batch while everything is still alive.
	for (auto &ent : manager->GetEntities())
	{
		if (ent && std::find(destroyQueue.begin(), destroyQueue.end(), ent->GetGUID()) != destroyQueue.end())
			ent->NotifyDestroy();
	}

	for (auto &guid : destroyQueue)
	{
		Entity *e = nullptr;
		for (auto &ent : manager->GetEntities())
		{
			if (ent->GetGUID() == guid)
			{
				e = ent.get();
				break;
			}
		}
		if (!e)
			continue;


		Entity *parent = e->GetParent();
		if (parent)
		{
			auto &siblings = parent->GetChildren();
			siblings.erase(
				std::remove(siblings.begin(), siblings.end(), e),
				siblings.end());
			e->ForceNullParent();
		}

		auto childrenCopy = e->GetChildren();
		for (auto *child : childrenCopy)
			if (child)
				child->ForceNullParent();
		e->GetChildren().clear();

		if (e->transform)
			e->transform->SetParent(nullptr);
	}

	// Remove all queued entities AFTER all cleanup
	for (auto &guid : destroyQueue)
		manager->RemoveEntityByGUID(guid);

	destroyQueue.clear();
}

void Engine::RemoveEntity(Entity *entity)
{
	manager->eraseEntity(entity);
}

// A string member, or "" if it is missing or null. Any other type is
// malformed and throws (the caller rejects the file).
static std::string StringOrEmpty(const json &object, const char *key)
{
	auto it = object.find(key);
	if (it == object.end() || it->is_null())
		return "";
	return it->get<std::string>();
}

std::vector<SerializedEntity> Engine::ParseFile(const std::string &fileName)
{
	std::vector<SerializedEntity> entities;

	std::ifstream file(fileName);

	if (!file.is_open())
	{
		LOG_ERROR("Failed to open: ", fileName.c_str());
		return entities;
	}

	json root;

	try
	{
		file >> root;
	}
	catch (const json::exception &e)
	{
		LOG_ERROR("JSON parse error: ", e.what());
		return entities;
	}

	// Upgrade older formats to the current one; refuse unknown/newer files
	// instead of half-reading them (a later save would then lose data).
	std::string migrationError;
	const int fileVersion = SceneFormat::VersionOf(root);
	if (!SceneFormat::Migrate(root, migrationError))
	{
		LOG_ERROR("Cannot load ", fileName.c_str(), ": ", migrationError);
		return entities;
	}
	if (fileVersion < SceneFormat::kCurrentVersion)
	{
		LOG_INFO("Loaded ", fileName.c_str(), " (format v", fileVersion, ", upgraded to v",
				 SceneFormat::kCurrentVersion, " in memory; saving will write v", SceneFormat::kCurrentVersion, ")");
	}

	try
	{
	for (auto &entityJson : root["entities"])
	{
		SerializedEntity entity;

		entity.SetName(StringOrEmpty(entityJson, "name"));

		entity.SetGUID(StringOrEmpty(entityJson, "guid"));

		entity.SetParentGUID(StringOrEmpty(entityJson, "parent"));

		if (!entityJson.contains("components"))
		{
			entities.push_back(entity);
			continue;
		}

		for (auto &compJson : entityJson["components"])
		{
			SerializedComponent component;

			component.SetType(StringOrEmpty(compJson, "type"));

			component.SetGUID(StringOrEmpty(compJson, "guid"));

			if (compJson.contains("fields") && compJson["fields"].is_object())
			{
				// Typed values go straight to the fields, which validate them.
				for (auto &[name, value] : compJson["fields"].items())
					component.AddSerializedField(name, value);
			}

			entity.GetComponents().push_back(std::move(component));
		}

		entities.push_back(std::move(entity));
	}
	}
	catch (const json::exception &e)
	{
		// e.g. "name" is a number. Load nothing rather than a partial scene.
		LOG_ERROR("Malformed scene data in ", fileName.c_str(), ": ", e.what());
		entities.clear();
	}

	return entities;
}

std::vector<Entity *> Engine::SpawnEntities(const std::vector<SerializedEntity> &entities)
{
	std::vector<Entity *> created;
	created.reserve(entities.size());

	std::unordered_map<std::string, Entity *> byGUID;

	// PASS 1: Create every entity and component.
	for (const auto &e : entities)
	{
		Entity *ent = new Entity(e.GetName(), e.GetGUID());

		for (const auto &c : e.GetComponents())
		{
			// EditorSprite was an editor-only component (now SceneSelectionTool);
			// old prefab files still list it. Skip it quietly.
			if (c.GetType() == "EditorSprite")
				continue;

			auto it = componentRegistry.find(c.GetType());

			if (it != componentRegistry.end())
			{
				LOG_DEBUG("Spawning component: ", c.GetType().c_str());

				it->second(ent, c);
			}
			else
			{
				LOG_WARNING("Unknown component: ", c.GetType().c_str());
			}
		}

		manager->addEntity(ent);
		created.push_back(ent);
		byGUID[ent->GetGUID()] = ent;
	}

	// PASS 2: Move deferred components into their actual component lists.
	manager->ValidateAdded();
	for (Entity *ent : created)
		ent->ValidateAddedComponents();

	// PASS 2b: Saved values win over defaults. A component's Init() may set
	// another component's values (e.g. FloorSquare::Init sets the Transform
	// scale); if it was added after that component's fields were applied, it
	// silently overwrote the saved value, so the result depended on component
	// order in the file. Re-apply every saved field now that all exist.
	for (size_t i = 0; i < entities.size(); ++i)
	{
		Entity *ent = created[i];
		for (const auto &serialized : entities[i].GetComponents())
		{
			if (serialized.GetGUID().empty())
				continue;
			Component *component = ent->TryGetComponent<Component>(serialized.GetGUID());
			if (!component)
				continue;
			for (const auto &field : component->GetSerializedFields())
			{
				auto it = serialized.GetFields().find(field->GetName());
				if (it != serialized.GetFields().end())
					field->Deserialize(it->second);
			}
		}
	}

	// PASS 3: Resolve entity/component pointers of the new entities.
	for (Entity *ent : created)
	{
		for (auto &component : ent->GetComponents())
		{
			if (auto *script = dynamic_cast<SerializableScript *>(component.get()))
				script->ResolvePointers();
		}
	}

	// PASS 4: Build entity hierarchy (parent may be new or already in the scene).
	for (size_t i = 0; i < entities.size(); ++i)
	{
		const std::string &parentGUID = entities[i].GetParentGUID();
		if (parentGUID.empty())
			continue;

		Entity *parent = nullptr;
		if (auto it = byGUID.find(parentGUID); it != byGUID.end())
		{
			parent = it->second;
		}
		else
		{
			for (auto &ent : manager->GetEntities())
			{
				if (ent && ent->GetGUID() == parentGUID)
				{
					parent = ent.get();
					break;
				}
			}
		}

		if (parent)
		{
			created[i]->SetParent(parent);
			LOG_DEBUG("Parented '", created[i]->GetName().c_str(), "' to '", parent->GetName().c_str(), "'");
		}
	}

	return created;
}

// Build:
void Engine::InitRuntime(const std::string &projectRoot, const std::string &startupScene)
{
	Logger::get().SetLogToFile(true, "runtime.log");
	LOG_INFO("RUNTIME 1: InitRuntime BEGIN");
	appMode = AppMode::Runtime;
	playing = true;
	isRunning = true;

	loading = false;

	LOG_INFO("RUNTIME 2: Creating window and world");
	InitCore("Game", 60);

	LOG_INFO("RUNTIME 6: Opening project");

	if (!OpenProject(projectRoot))
	{
		LOG_ERROR(
			"Runtime failed to open project: ",
			projectRoot.c_str());

		isRunning = false;
		return;
	}

	LOG_INFO("RUNTIME 7: Project opened");

	LOG_INFO("RUNTIME 8: Components registered");

	LOG_INFO(
		"RUNTIME 9: Loading scene: ",
		startupScene.c_str());

	if (!Load(startupScene))
	{
		LOG_ERROR(
			"Runtime failed to load startup scene: ",
			startupScene.c_str());

		isRunning = false;
		return;
	}

	// Load() already ran Awake on the scene's entities, because the game is
	// playing (appMode Runtime starts with playing = true).
	LOG_INFO("RUNTIME 10: Scene loaded and awakened");

	ResetFixedTimestep();
	deltaClock.restart(); // don't count load time as the first frame

	LOG_INFO("RUNTIME 12: InitRuntime COMPLETE");
}

void Engine::RenderRuntime()
{
	window->clear();

	manager->draw();

	window->display();
}