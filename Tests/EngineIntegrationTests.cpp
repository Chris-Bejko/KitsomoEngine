// Integration tests that run the real engine (headless): scenes and prefabs on
// disk, play mode, physics, collisions, destruction. Each runs in its own
// process with a throwaway project (see HeadlessEngine.h).

#include "IntegrationTest.h"
#include "HeadlessEngine.h"

#include <fstream>

#include "BoxCollider.h"
#include "CircleCollider.h"
#include "ComponentRegistry.h"
#include "ComponentTypeRegistry.h"
#include "EditorApp.h"
#include "Entity.h"
#include "Handle.h"
#include "Rigidbody.h"
#include "SerializableScript.h"
#include "Transform.h"
#include "nlohmann/json.hpp"

namespace fs = std::filesystem;
using IntegrationTest::NearlyEqual;

// ---- Test components ----------------------------------------------------------

// A script holding a reference to another entity, saved like any project
// script's reference field.
class IT_RefHolder : public SerializableScript
{
public:
    Handle<Entity> target;

    bool Init() override
    {
        Field("target", target);
        return true;
    }
};
DECLARE_COMPONENT_RULES(IT_RefHolder, false)

// Counts the collision/trigger callbacks its entity receives.
class IT_ContactRecorder : public Component
{
public:
    int collisionEnter = 0, collisionStay = 0, collisionExit = 0;
    int triggerEnter = 0, triggerStay = 0, triggerExit = 0;
    std::string lastOther;
    bool destroyOtherOnEnter = false;

    void OnCollisionEnter(Collider &other) override { ++collisionEnter; Seen(other); }
    void OnCollisionStay(Collider &other) override { ++collisionStay; Seen(other); }
    void OnCollisionExit(Collider &other) override { ++collisionExit; Seen(other); }
    void OnTriggerEnter(Collider &other) override { ++triggerEnter; Seen(other); }
    void OnTriggerStay(Collider &other) override { ++triggerStay; Seen(other); }
    void OnTriggerExit(Collider &other) override { ++triggerExit; Seen(other); }

private:
    void Seen(Collider &other)
    {
        lastOther = other.entity->GetName();
        if (destroyOtherOnEnter && (collisionEnter + triggerEnter) == 1)
            other.entity->Destroy();
    }
};

// Counts OnDestroy, to check destruction reaches every component.
class IT_DestroyCounter : public Component
{
public:
    static int destroyed;
    void OnDestroy() override { ++destroyed; }
};
int IT_DestroyCounter::destroyed = 0;

namespace
{
    // Registered before the engine starts, like engine components.
    const bool registered = [] {
        ComponentRegistry::get().Register<IT_RefHolder>("IT_RefHolder");
        ComponentTypeRegistry::get().RegisterType<IT_ContactRecorder>("IT_ContactRecorder");
        ComponentTypeRegistry::get().RegisterType<IT_DestroyCounter>("IT_DestroyCounter");
        return true;
    }();

    nlohmann::json ReadJson(const fs::path &path)
    {
        std::ifstream in(path);
        return nlohmann::json::parse(in);
    }

    // A body that falls under gravity, with a circle collider (circles follow
    // the Transform; a box without a Sprite is a fixed world rectangle).
    Entity *MakeBall(HeadlessEngine &h, const std::string &name, Vector2F position, float radius = 10.f)
    {
        Entity *ball = new Entity(name);
        ball->transform->position = position;
        ball->AddComponent<Rigidbody>();
        ball->AddComponent<CircleCollider>(name, radius);
        return h.Spawn(ball);
    }

    // A circle with no Rigidbody: moved only by the test, never pushed.
    Entity *MakeMarker(HeadlessEngine &h, const std::string &name, Vector2F position, bool trigger = false)
    {
        Entity *marker = new Entity(name);
        marker->transform->position = position;
        marker->AddComponent<CircleCollider>(name, 10.f, trigger);
        marker->AddComponent<IT_ContactRecorder>();
        return h.Spawn(marker);
    }
}

// ---- Scenes -------------------------------------------------------------------

INTEGRATION_TEST(SceneSaveLoadRoundTrip)
{
    HeadlessEngine h("SceneSaveLoadRoundTrip");

    Entity *ground = new Entity("Ground");
    ground->AddComponent<BoxCollider>("floor", sf::FloatRect(0, 500, 800, 40));
    Rigidbody *groundBody = ground->AddComponent<Rigidbody>();
    groundBody->SetStatic(true);
    groundBody->SetMass(3.f);
    h.Spawn(ground);

    Entity *lamp = new Entity("Lamp");
    lamp->transform->position = Vector2F(10, 20);
    lamp->transform->rotation = 30.f;
    lamp->transform->scale = Vector2F(2, 2);
    lamp->AddComponent<CircleCollider>("lamp", 12.f, true);
    h.Spawn(lamp);
    lamp->SetParent(ground);

    const std::string groundGUID = ground->GetGUID(), lampGUID = lamp->GetGUID();
    const fs::path first = h.ProjectRoot() / "Assets/Scenes/RoundTrip.scene";
    h.engine().Save(first.string());
    CHECK(fs::exists(first));

    h.manager().DestroyAllEntities();
    CHECK(h.manager().GetEntities().empty());

    SceneManager::get().LoadScene("RoundTrip");
    h.manager().ValidateAdded();

    CHECK(h.manager().GetEntities().size() == 2);
    Entity *loadedGround = h.Find("Ground");
    Entity *loadedLamp = h.Find("Lamp");
    if (!CHECK(loadedGround && loadedLamp))
        return;

    CHECK(loadedGround->GetGUID() == groundGUID);
    CHECK(loadedLamp->GetGUID() == lampGUID);
    CHECK(loadedLamp->GetParent() == loadedGround);
    CHECK(loadedLamp->transform->position == Vector2F(10, 20));
    CHECK(NearlyEqual(loadedLamp->transform->rotation, 30.f));
    CHECK(loadedLamp->transform->scale == Vector2F(2, 2));

    CircleCollider *circle = loadedLamp->GetComponentOfType<CircleCollider>();
    if (CHECK(circle != nullptr))
    {
        CHECK(NearlyEqual(circle->GetRadius(), 12.f));
        CHECK(circle->IsTrigger());
        CHECK(circle->GetCollisionTag() == "lamp");
    }
    BoxCollider *box = loadedGround->GetComponentOfType<BoxCollider>();
    if (CHECK(box != nullptr))
        CHECK(box->GetHitbox() == sf::FloatRect(0, 500, 800, 40));
    Rigidbody *body = loadedGround->GetComponentOfType<Rigidbody>();
    if (CHECK(body != nullptr))
    {
        CHECK(body->IsStatic());
        CHECK(NearlyEqual(body->GetMass(), 3.f));
    }

    // Saving what was loaded writes the same file.
    const fs::path second = h.ProjectRoot() / "Assets/Scenes/RoundTrip2.scene";
    h.engine().Save(second.string());
    CHECK(ReadJson(first) == ReadJson(second));
}

INTEGRATION_TEST(SceneReplaceKeepsPersistentEntities)
{
    HeadlessEngine h("SceneReplaceKeepsPersistentEntities");

    h.Spawn(new Entity("FromA"));
    h.engine().Save((h.ProjectRoot() / "Assets/Scenes/A.scene").string());
    h.manager().DestroyAllEntities();
    h.Spawn(new Entity("FromB"));
    h.engine().Save((h.ProjectRoot() / "Assets/Scenes/B.scene").string());
    h.manager().DestroyAllEntities();

    SceneManager::get().LoadScene("A");
    h.manager().ValidateAdded();
    Entity *keeper = h.Spawn(new Entity("Keeper"));
    SceneManager::get().DontDestroyOnLoad(keeper);

    // Replace: A's entities go, the persistent one stays.
    SceneManager::get().LoadScene("B", SceneLoadMode::Replace);
    h.engine().ProcessDestroyQueue();
    h.manager().ValidateAdded();
    CHECK(h.Find("FromA") == nullptr);
    CHECK(h.Find("FromB") != nullptr);
    CHECK(h.Find("Keeper") != nullptr);
    CHECK(SceneManager::get().GetCurrentScene() == "B");

    // Additive: adds A on top.
    SceneManager::get().LoadScene("A", SceneLoadMode::Additive);
    h.manager().ValidateAdded();
    CHECK(h.Find("FromA") != nullptr);
    CHECK(h.Find("FromB") != nullptr);
    CHECK(h.Find("Keeper") != nullptr);
    CHECK(SceneManager::get().GetLoadedScenes().size() == 2);
}

INTEGRATION_TEST(SceneEmptySceneLoadsAndMissingSceneFails)
{
    HeadlessEngine h("SceneEmptySceneLoadsAndMissingSceneFails");

    // An empty scene is a valid scene.
    h.engine().Save((h.ProjectRoot() / "Assets/Scenes/Empty.scene").string());
    CHECK(h.engine().Load("Empty"));
    h.manager().ValidateAdded();
    CHECK(h.manager().GetEntities().empty());

    // A scene that doesn't exist, or can't be parsed, fails and changes nothing.
    h.Spawn(new Entity("Survivor"));
    CHECK(!h.engine().Load("DoesNotExist"));
    std::ofstream(h.ProjectRoot() / "Assets/Scenes/Broken.scene") << "{ not json";
    CHECK(!h.engine().Load("Broken"));
    h.manager().ValidateAdded();
    CHECK(h.Find("Survivor") != nullptr);
    CHECK(!h.engine().IsLoading());
}

INTEGRATION_TEST(SceneReferencesResolveAfterLoad)
{
    HeadlessEngine h("SceneReferencesResolveAfterLoad");

    Entity *holder = new Entity("Holder");
    Entity *target = h.Spawn(new Entity("Target"));
    holder->AddComponent<IT_RefHolder>()->target = target;
    h.Spawn(holder);

    h.engine().Save((h.ProjectRoot() / "Assets/Scenes/Refs.scene").string());
    h.manager().DestroyAllEntities();
    CHECK(h.engine().Load("Refs"));
    h.manager().ValidateAdded();
    for (auto &e : h.manager().GetEntities())
        e->Awake(); // resolves reference fields

    Entity *loadedHolder = h.Find("Holder");
    Entity *loadedTarget = h.Find("Target");
    if (!CHECK(loadedHolder && loadedTarget))
        return;
    IT_RefHolder *ref = loadedHolder->GetComponentOfType<IT_RefHolder>();
    if (CHECK(ref != nullptr))
        CHECK(ref->target.Get() == loadedTarget);
}

// ---- Prefabs --------------------------------------------------------------------

INTEGRATION_TEST(PrefabInstancesAreIndependentCopies)
{
    HeadlessEngine h("PrefabInstancesAreIndependentCopies");

    Entity *turret = h.Spawn(new Entity("Turret"));
    Entity *barrel = h.Spawn(new Entity("Barrel"));
    barrel->SetParent(turret);
    barrel->transform->position = Vector2F(5, 0);
    h.engine().SavePrefab(turret);
    CHECK(fs::exists(h.ProjectRoot() / "Assets/Prefabs/Turret.prefab"));
    const std::string originalGUIDs[] = {turret->GetGUID(), barrel->GetGUID()};

    Entity *first = h.engine().SpawnPrefab("Turret", Vector2F(100, 50));
    Entity *second = h.engine().SpawnPrefab("Turret", Vector2F(-30, 7));
    h.manager().ValidateAdded();
    if (!CHECK(first && second))
        return;

    CHECK(first->transform->position == Vector2F(100, 50));
    CHECK(second->transform->position == Vector2F(-30, 7));
    CHECK(first->GetName() != second->GetName()); // names made unique
    for (Entity *instance : {first, second})
    {
        CHECK(instance->GetGUID() != originalGUIDs[0]);
        if (!CHECK(instance->GetChildren().size() == 1))
            continue;
        Entity *child = instance->GetChildren().front();
        CHECK(child->GetParent() == instance);
        CHECK(child->GetGUID() != originalGUIDs[1]);
        CHECK(child->transform->position == Vector2F(5, 0));
    }
    CHECK(first->GetChildren().front() != second->GetChildren().front());
    CHECK(first->GetGUID() != second->GetGUID());
    CHECK(h.manager().GetEntities().size() == 6);
}

INTEGRATION_TEST(PrefabInternalReferencesPointIntoTheInstance)
{
    HeadlessEngine h("PrefabInternalReferencesPointIntoTheInstance");

    Entity *root = new Entity("Pair");
    IT_RefHolder *ref = root->AddComponent<IT_RefHolder>();
    h.Spawn(root);
    Entity *partner = h.Spawn(new Entity("Partner"));
    partner->SetParent(root);
    ref->target = partner;
    h.engine().SavePrefab(root);

    Entity *first = h.engine().SpawnPrefab("Pair", Vector2F(0, 0));
    Entity *second = h.engine().SpawnPrefab("Pair", Vector2F(0, 0));
    h.manager().ValidateAdded();
    if (!CHECK(first && second))
        return;
    first->Awake();
    second->Awake();

    for (Entity *instance : {first, second})
    {
        IT_RefHolder *instanceRef = instance->GetComponentOfType<IT_RefHolder>();
        if (!CHECK(instanceRef != nullptr) || !CHECK(instance->GetChildren().size() == 1))
            continue;
        // Its own child: not the original, not the other instance's.
        CHECK(instanceRef->target.Get() == instance->GetChildren().front());
    }
}

// ---- Play mode ------------------------------------------------------------------

INTEGRATION_TEST(PlayModeStopRestoresTheEditScene)
{
    HeadlessEngine h("PlayModeStopRestoresTheEditScene");
    EditorApp &editor = EditorApp::get();

    Entity *ball = MakeBall(h, "Ball", Vector2F(0, 0));
    ball->transform->position = Vector2F(3, 4); // an edit that was never saved
    const std::string ballGUID = ball->GetGUID();

    editor.Play();
    CHECK(editor.GetPlayState() == EditorApp::PlayState::Playing);
    CHECK(h.engine().IsPlaying());
    h.Run(1.f);
    CHECK(ball->transform->position.y > 4.f); // it fell
    h.Spawn(new Entity("SpawnedDuringPlay"));

    // Pause keeps the play scene; Stop throws it away.
    editor.Pause();
    CHECK(!h.engine().IsPlaying());
    CHECK(h.Find("SpawnedDuringPlay") != nullptr);

    editor.Stop();
    h.manager().ValidateAdded();
    CHECK(editor.GetPlayState() == EditorApp::PlayState::Edit);
    CHECK(h.Find("SpawnedDuringPlay") == nullptr);
    CHECK(h.manager().GetEntities().size() == 1);
    Entity *restored = h.Find("Ball");
    if (!CHECK(restored != nullptr))
        return;
    CHECK(restored->GetGUID() == ballGUID);
    CHECK(restored->transform->position == Vector2F(3, 4));
    Rigidbody *body = restored->GetComponentOfType<Rigidbody>();
    if (CHECK(body != nullptr))
        CHECK(body->GetVelocity() == Vector2F(0, 0));
}

// ---- Physics ----------------------------------------------------------------------

INTEGRATION_TEST(PhysicsGravityAcceleratesBodies)
{
    HeadlessEngine h("PhysicsGravityAcceleratesBodies");
    Entity *ball = MakeBall(h, "Ball", Vector2F(0, 0));
    Rigidbody *body = ball->GetComponentOfType<Rigidbody>();

    h.engine().BeginPlay();
    h.Run(1.f);

    // 60 steps of 1/60 s: v = g * t, and y is the sum of each step's v * dt.
    CHECK(NearlyEqual(body->GetVelocity().y, GRAVITY, 0.01f));
    CHECK(NearlyEqual(ball->transform->position.y, GRAVITY * (1.f / 3600.f) * (60 * 61 / 2), 0.01f));
    CHECK(NearlyEqual(ball->transform->position.x, 0.f));

    // Gravity scale and turning it off.
    body->SetGravityScale(0.f);
    const float vy = body->GetVelocity().y;
    h.Run(0.5f);
    CHECK(NearlyEqual(body->GetVelocity().y, vy, 0.01f));
}

INTEGRATION_TEST(PhysicsIsIndependentOfFrameRate)
{
    HeadlessEngine h("PhysicsIsIndependentOfFrameRate");

    Entity *smooth = MakeBall(h, "Smooth", Vector2F(0, 0));
    h.engine().BeginPlay();
    h.Run(2.f, 1.f / 60.f);
    const Vector2F smoothPosition = smooth->transform->position;
    h.manager().DestroyAllEntities();

    // Same 2 s at 20 fps: 3 physics steps per frame instead of 1.
    Entity *choppy = MakeBall(h, "Choppy", Vector2F(0, 0));
    h.engine().BeginPlay();
    h.Run(2.f, 1.f / 20.f);

    // Equal up to one step's worth of movement (float rounding in the
    // accumulator can shift a step to the next frame).
    const float oneStep = choppy->GetComponentOfType<Rigidbody>()->GetVelocity().y * h.engine().GetFixedDeltaTime();
    CHECK(NearlyEqual(choppy->transform->position.y, smoothPosition.y, oneStep * 1.01f));

    // A long stall (e.g. a breakpoint) runs at most 5 steps, not hundreds.
    const float before = choppy->transform->position.y;
    h.engine().StepGameplay(10.f);
    const float fall = choppy->transform->position.y - before;
    CHECK(fall > 0.f);
    CHECK(fall < choppy->GetComponentOfType<Rigidbody>()->GetVelocity().y * (6.f / 60.f));
}

INTEGRATION_TEST(PhysicsForcesImpulsesAndVelocityChanges)
{
    HeadlessEngine h("PhysicsForcesImpulsesAndVelocityChanges");
    Entity *ball = MakeBall(h, "Ball", Vector2F(0, 0));
    Rigidbody *body = ball->GetComponentOfType<Rigidbody>();
    body->SetGravityScale(0.f);
    body->SetMass(2.f);
    h.engine().BeginPlay();
    const float dt = h.engine().GetFixedDeltaTime();

    // Impulse: dv = J / mass.
    body->AddImpulse(Vector2F(10, 0));
    h.Run(dt);
    CHECK(NearlyEqual(body->GetVelocity().x, 5.f));

    // Velocity change ignores mass.
    body->AddVelocityChange(Vector2F(0, 4));
    h.Run(dt);
    CHECK(NearlyEqual(body->GetVelocity().y, 4.f));

    // A force acts for one step: dv = F / mass * dt, then it is used up.
    body->AddForce(Vector2F(120, 0));
    h.Run(dt);
    CHECK(NearlyEqual(body->GetVelocity().x, 5.f + 60.f * dt));
    h.Run(dt);
    CHECK(NearlyEqual(body->GetVelocity().x, 5.f + 60.f * dt));
    CHECK(body->GetForce() == Vector2F(0, 0));

    // Static bodies ignore all of it.
    body->SetStatic(true);
    const Vector2F at = ball->transform->position;
    body->AddImpulse(Vector2F(100, 100));
    h.Run(0.5f);
    CHECK(ball->transform->position == at);
}

INTEGRATION_TEST(PhysicsBodyLandsOnStaticFloor)
{
    HeadlessEngine h("PhysicsBodyLandsOnStaticFloor");

    // Floor: a static box from y = 100 down. Ball: radius 10, starting above.
    Entity *floor = new Entity("Floor");
    floor->AddComponent<BoxCollider>("floor", sf::FloatRect(-500, 100, 1000, 50));
    floor->AddComponent<Rigidbody>()->SetStatic(true);
    h.Spawn(floor);
    Entity *ball = MakeBall(h, "Ball", Vector2F(0, 0));
    Rigidbody *body = ball->GetComponentOfType<Rigidbody>();
    body->SetBounciness(0.f);

    h.engine().BeginPlay();
    h.Run(5.f);

    // It rests on the floor (bottom at y = 100, within a step of sinking),
    // instead of falling through, and has stopped.
    const float bottom = ball->transform->position.y + 10.f;
    CHECK(bottom <= 101.f);
    CHECK(bottom >= 98.f);
    CHECK(std::fabs(body->GetVelocity().y) < 1.f);
    CHECK(floor->transform->position == Vector2F(0, 0)); // static: never pushed
}

// ---- Collisions ---------------------------------------------------------------------

INTEGRATION_TEST(CollisionCallbacksEnterStayExit)
{
    HeadlessEngine h("CollisionCallbacksEnterStayExit");
    Entity *a = MakeMarker(h, "A", Vector2F(0, 0));
    Entity *b = MakeMarker(h, "B", Vector2F(100, 0));
    auto *ra = a->GetComponentOfType<IT_ContactRecorder>();
    auto *rb = b->GetComponentOfType<IT_ContactRecorder>();
    h.engine().BeginPlay();
    const float step = h.engine().GetFixedDeltaTime();

    h.Run(step);
    CHECK(ra->collisionEnter == 0);

    b->transform->position = Vector2F(15, 0); // overlapping (radii 10 + 10)
    h.Run(step);
    CHECK(ra->collisionEnter == 1);
    CHECK(rb->collisionEnter == 1);
    CHECK(ra->lastOther == "B");
    CHECK(rb->lastOther == "A");

    h.Run(step * 3);
    CHECK(ra->collisionEnter == 1); // only once
    CHECK(ra->collisionStay == 3);
    CHECK(rb->collisionStay == 3);

    b->transform->position = Vector2F(100, 0);
    h.Run(step);
    CHECK(ra->collisionExit == 1);
    CHECK(rb->collisionExit == 1);
    h.Run(step * 2);
    CHECK(ra->collisionExit == 1);
    CHECK(ra->triggerEnter + ra->triggerStay + ra->triggerExit == 0);
}

INTEGRATION_TEST(CollisionTriggersDontPushBodies)
{
    HeadlessEngine h("CollisionTriggersDontPushBodies");
    Entity *zone = MakeMarker(h, "Zone", Vector2F(0, 0), /*trigger=*/true);
    Entity *ball = MakeBall(h, "Ball", Vector2F(0, 0));
    ball->AddComponent<IT_ContactRecorder>();
    ball->ValidateAddedComponents();
    ball->GetComponentOfType<Rigidbody>()->SetGravityScale(0.f);
    h.engine().BeginPlay();

    h.Run(h.engine().GetFixedDeltaTime() * 2);

    // Either side being a trigger makes it a trigger contact for both.
    auto *zoneRecorder = zone->GetComponentOfType<IT_ContactRecorder>();
    auto *ballRecorder = ball->GetComponentOfType<IT_ContactRecorder>();
    CHECK(zoneRecorder->triggerEnter == 1);
    CHECK(ballRecorder->triggerEnter == 1);
    CHECK(zoneRecorder->triggerStay == 1);
    CHECK(zoneRecorder->collisionEnter + ballRecorder->collisionEnter == 0);
    CHECK(ball->transform->position == Vector2F(0, 0)); // not pushed out
}

INTEGRATION_TEST(CollisionInactiveEntitiesAreIgnored)
{
    HeadlessEngine h("CollisionInactiveEntitiesAreIgnored");
    Entity *a = MakeMarker(h, "A", Vector2F(0, 0));
    Entity *b = MakeMarker(h, "B", Vector2F(5, 0));
    b->SetActive(false);
    h.engine().BeginPlay();
    const float step = h.engine().GetFixedDeltaTime();

    h.Run(step * 2);
    CHECK(a->GetComponentOfType<IT_ContactRecorder>()->collisionEnter == 0);

    b->SetActive(true);
    h.Run(step);
    CHECK(a->GetComponentOfType<IT_ContactRecorder>()->collisionEnter == 1);
}

INTEGRATION_TEST(CollisionDestroyingAnEntityInACallbackIsSafe)
{
    HeadlessEngine h("CollisionDestroyingAnEntityInACallbackIsSafe");
    Entity *bullet = MakeMarker(h, "Bullet", Vector2F(0, 0));
    MakeMarker(h, "Enemy", Vector2F(5, 0));
    MakeMarker(h, "Bystander", Vector2F(-5, 0));
    bullet->GetComponentOfType<IT_ContactRecorder>()->destroyOtherOnEnter = true;
    h.engine().BeginPlay();
    const float step = h.engine().GetFixedDeltaTime();

    h.Run(step);
    h.engine().ProcessDestroyQueue();
    h.Run(step * 3);
    h.engine().ProcessDestroyQueue();

    // The first entity it touched is gone; no crash, and no callbacks about it
    // after it was destroyed.
    auto *recorder = bullet->GetComponentOfType<IT_ContactRecorder>();
    const bool enemyGone = h.Find("Enemy") == nullptr;
    const bool bystanderGone = h.Find("Bystander") == nullptr;
    CHECK(enemyGone != bystanderGone);
    CHECK(recorder->collisionEnter == 2);
    CHECK(recorder->collisionExit == 0);
    CHECK(recorder->lastOther == (enemyGone ? "Bystander" : "Enemy"));
}

// ---- Destruction and handles ------------------------------------------------------------

INTEGRATION_TEST(DestroyRemovesChildrenAndNullsHandles)
{
    HeadlessEngine h("DestroyRemovesChildrenAndNullsHandles");
    IT_DestroyCounter::destroyed = 0;

    Entity *parent = new Entity("Parent");
    parent->AddComponent<IT_DestroyCounter>();
    h.Spawn(parent);
    Entity *child = new Entity("Child");
    child->AddComponent<IT_DestroyCounter>();
    h.Spawn(child);
    child->SetParent(parent);
    Entity *grandchild = h.Spawn(new Entity("Grandchild"));
    grandchild->SetParent(child);
    Entity *other = h.Spawn(new Entity("Other"));

    Handle<Entity> toParent = parent, toGrandchild = grandchild, toOther = other;
    Handle<Transform> toChildTransform = child->transform;

    parent->Destroy();
    h.engine().ProcessDestroyQueue();

    CHECK(h.manager().GetEntities().size() == 1);
    CHECK(h.Find("Other") == other);
    CHECK(IT_DestroyCounter::destroyed == 2); // OnDestroy reached parent and child
    CHECK(!toParent);
    CHECK(toParent.IsDestroyed());
    CHECK(!toGrandchild);
    CHECK(!toChildTransform);
    CHECK(toOther.Get() == other);
}
