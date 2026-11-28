#include "SceneSelectionTool.h"

#include <cmath>

#include "imgui.h"

#include "AssetManager.h"
#include "Canvas.h"
#include "ColliderEditTool.h"
#include "EditorApp.h"
#include "Engine.h"
#include "Entity.h"
#include "GizmoSystem.h"
#include "ReferenceLookup.h"
#include "Sprite.h"
#include "Transform.h"
#include "UIRect.h"

namespace
{
    const char *kIconPath = "Assets/Textures/editor_entity.png"; // engine asset, not project

    bool IsPickable(Entity *entity)
    {
        if (!entity || entity->IsPendingDestroy() || !entity->IsActiveInHierarchy())
            return false;

        // A collider being edited owns the mouse for its handles.
        return !ColliderEditTool::get().IsEditingEntity(entity);
    }

    float WorldUnitsPerPixel(const sf::RenderWindow &window)
    {
        return window.getView().getSize().x / static_cast<float>(window.getSize().x);
    }
}

SceneSelectionTool &SceneSelectionTool::get()
{
    static SceneSelectionTool instance;
    return instance;
}

void SceneSelectionTool::Reset()
{
    if (dragging || pendingDrag)
        EditorApp::get().TriggerDragging("");
    targetGUID.clear();
    wasPressed = false;
    pendingDrag = false;
    dragging = false;
    holdTime = 0.f;
}

void SceneSelectionTool::EnsureIconLoaded()
{
    if (iconLoaded)
        return;
    iconLoaded = true;
    AssetManager::get().loadTexture(kIconPath, /*isEditorAsset=*/true);
    icon = AssetManager::get().getTexture(kIconPath, /*isEditorAsset=*/true);
}

bool SceneSelectionTool::HasOwnVisual(Entity *entity) const
{
    return entity->HasComponent<Sprite>() || entity->HasComponent<UIRect>();
}

sf::FloatRect SceneSelectionTool::IconBounds(Entity *entity) const
{
    const float size = kIconPixels * WorldUnitsPerPixel(Engine::get().GetWindow());
    const Vector2F pos = entity->transform->GetWorldPosition();
    return sf::FloatRect(pos.x - size * 0.5f, pos.y - size * 0.5f, size, size);
}

bool SceneSelectionTool::IsUnderMouse(Entity *entity, const sf::Vector2f &mouseWorld, const sf::Vector2f &mouseScreen) const
{
    if (auto *ui = entity->TryGetComponent<UIRect>())
        return ui->GetScreenRect().contains(mouseScreen);
    if (auto *sprite = entity->TryGetComponent<Sprite>())
        return sprite->GetGlobalBounds().contains(mouseWorld);
    return IconBounds(entity).contains(mouseWorld);
}

Entity *SceneSelectionTool::PickEntity(const sf::Vector2f &mouseWorld, const sf::Vector2f &mouseScreen) const
{
    // Last match wins, as before (each entity used to claim the click in turn).
    Entity *hit = nullptr;
    for (auto &entity : Engine::get().GetManager()->GetEntities())
    {
        if (IsPickable(entity.get()) && IsUnderMouse(entity.get(), mouseWorld, mouseScreen))
            hit = entity.get();
    }
    return hit;
}

void SceneSelectionTool::DragTo(Entity *entity, const sf::Vector2f &mouseWorld, const sf::Vector2f &mouseScreen) const
{
    if (entity->HasComponent<Canvas>())
        return; // canvases are layout roots, not draggable

    if (auto *ui = entity->TryGetComponent<UIRect>())
    {
        const sf::Vector2f delta = mouseScreen - dragStartMouse;
        ui->anchorOffset.x = dragStartAnchor.x + delta.x;
        ui->anchorOffset.y = dragStartAnchor.y + delta.y;
        return;
    }

    const sf::Vector2f worldTarget = mouseWorld - grabOffsetWorld;
    Transform *transform = entity->transform;

    if (Transform *parent = transform->GetParent())
    {
        // Convert the world-space target into the parent's local space.
        const Vector2F parentWorld = parent->GetWorldPosition();
        const float parentRot = parent->GetWorldRotation() * 3.14159f / 180.f;
        const Vector2F parentScale = parent->GetWorldScale();
        const float dx = worldTarget.x - parentWorld.x;
        const float dy = worldTarget.y - parentWorld.y;
        const float cosR = std::cos(-parentRot);
        const float sinR = std::sin(-parentRot);
        transform->position = Vector2F((dx * cosR - dy * sinR) / parentScale.x, (dx * sinR + dy * cosR) / parentScale.y);
    }
    else
    {
        transform->position = Vector2F(worldTarget.x, worldTarget.y);
    }
}

void SceneSelectionTool::Update(float dt)
{
    clock += dt;

    Engine &engine = Engine::get();
    if (!engine.ShowEditorTools() || !engine.GetManager())
    {
        Reset();
        return;
    }
    EnsureIconLoaded();

    sf::RenderWindow &window = engine.GetWindow();
    const sf::Vector2i pixel = sf::Mouse::getPosition(window);
    const sf::Vector2f mouseScreen = window.mapPixelToCoords(pixel, window.getDefaultView());
    const sf::Vector2f mouseWorld = window.mapPixelToCoords(pixel);

    if (!sf::Mouse::isButtonPressed(sf::Mouse::Left))
    {
        // As before: releasing the button ends any scene drag.
        if (EditorApp::get().DraggingEntity())
            EditorApp::get().TriggerDragging("");
        Reset();
        return;
    }

    // ---- new press: pick and select --------------------------------------------
    if (!wasPressed)
    {
        wasPressed = true;

        // A click on an editor panel, or while something else is dragging
        // (gizmo handle, hierarchy), is not a scene click.
        if (ImGui::GetIO().WantCaptureMouse || EditorApp::get().DraggingEntity())
            return;

        Entity *hit = PickEntity(mouseWorld, mouseScreen);
        if (!hit)
            return;

        targetGUID = hit->GetGUID();
        GizmoSystem::get().SetSelectedEntity(hit);

        if (lastClickGUID == targetGUID && lastClickTime >= 0.f && clock - lastClickTime < kDoubleClickSeconds)
        {
            EditorApp::get().FocusOnEntity(hit);
            lastClickTime = -1.f;
        }
        else
        {
            lastClickGUID = targetGUID;
            lastClickTime = clock;
        }

        pendingDrag = true;
        holdTime = 0.f;
        if (auto *ui = hit->TryGetComponent<UIRect>())
        {
            dragStartAnchor = sf::Vector2f(ui->anchorOffset.x, ui->anchorOffset.y);
            dragStartMouse = mouseScreen;
        }
        else
        {
            const Vector2F pos = hit->transform->GetWorldPosition();
            grabOffsetWorld = mouseWorld - sf::Vector2f(pos.x, pos.y);
        }
        return;
    }

    // ---- held: maybe start dragging, then drag ---------------------------------
    if (targetGUID.empty())
        return;

    Entity *target = ReferenceLookup::FindEntity(targetGUID);
    if (!target)
    {
        Reset();
        wasPressed = true; // still held; don't treat the next frame as a new press
        return;
    }

    if (pendingDrag)
    {
        // A press that slides off the entity before the delay is just a click.
        if (!IsUnderMouse(target, mouseWorld, mouseScreen))
        {
            pendingDrag = false;
            targetGUID.clear();
            return;
        }

        holdTime += dt;
        if (holdTime >= kDragDelay)
        {
            EditorApp::get().TriggerDragging(target->GetName());
            EditorApp::get().ClearInspector();
            target->displayComponents = true;
            engine.GetManager()->SetSelectedEntity(target);
            dragging = true;
            pendingDrag = false;
        }
    }

    if (dragging)
        DragTo(target, mouseWorld, mouseScreen);
}

void SceneSelectionTool::Draw()
{
    Engine &engine = Engine::get();
    if (!engine.ShowEditorTools() || !engine.GetManager() || !icon)
        return;

    sf::RenderWindow &window = engine.GetWindow();
    sf::Sprite marker(*icon);
    marker.setOrigin(static_cast<sf::Vector2f>(icon->getSize()) / 2.f);
    const float scale = kIconPixels * WorldUnitsPerPixel(window) / static_cast<float>(icon->getSize().x);
    marker.setScale(scale, scale);

    for (auto &entity : engine.GetManager()->GetEntities())
    {
        if (!entity || entity->IsPendingDestroy() || !entity->IsActiveInHierarchy() || HasOwnVisual(entity.get()))
            continue;
        const Vector2F pos = entity->transform->GetWorldPosition();
        marker.setPosition(pos.x, pos.y);
        window.draw(marker);
    }
}
