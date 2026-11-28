#include "EditorSprite.h"
#include "imgui.h"
#include "Engine.h"
#include "Transform.h"
#include "imguiHandler.h"
#include "GizmoSystem.h"
#include "UIRect.h"
#include "Canvas.h"
#include "ComponentRegistry.h"

REGISTER_COMPONENT(EditorSprite)
bool EditorSprite::Init()
{
    // The icon only matters in the editor; the exported game ships without it.
    if (!Engine::get().IsEditorApp())
        return true;

    // Editor asset: lives in the ENGINE's Assets folder, not the project's.
    // (This used to load via the project path but look up via the engine path,
    // so it always failed.)
    std::string textureId = "Assets/Textures/editor_entity.png";
    _texture.SetPath(textureId);
    AssetManager::get().loadTexture(_texture.GetPath(), /*isEditorAsset=*/true);
    texture = AssetManager::get().getTexture(_texture.GetPath(), /*isEditorAsset=*/true);

    // A missing icon must not disable the component: it also does scene-view
    // click selection, which works from the entity's Sprite/UIRect bounds.
    if (!texture)
        return true;

    sprite.setTexture(*texture);
    sprite.setOrigin((sf::Vector2f)texture->getSize() / 2.f);
    sprite.setScale(0.05f, 0.05f);
    return true;
}

void EditorSprite::draw()
{
    if (!Engine::get().ShowEditorTools() || !showIcon)
        return; // invisible in play mode, and for entities that draw themselves
    Engine::get().GetWindow().draw(sprite);
}
void EditorSprite::updateEngine(float dt)
{
    bool isUI = entity->HasComponent<UIRect>();

    // Get correct mouse positions
    sf::Vector2i pixelPos = sf::Mouse::getPosition(Engine::get().GetWindow());
    sf::View defaultView = Engine::get().GetWindow().getDefaultView();
    
    // Screen space mouse (for UI) - use default view mapping
    sf::Vector2f mouseScreen = Engine::get().GetWindow().mapPixelToCoords(pixelPos, defaultView);
    // World space mouse (for world entities)
    sf::Vector2f mouseWorld = Engine::get().GetWindow().mapPixelToCoords(pixelPos);

    // Update sprite position
    if (isUI)
    {
        auto& ui = entity->GetComponent<UIRect>();
        auto rect = ui.GetScreenRect();
        sf::Vector2f center(rect.left + rect.width * 0.5f,
                            rect.top  + rect.height * 0.5f);
        // Convert screen pos to world pos for sprite rendering
        auto worldPos = Engine::get().GetWindow().mapPixelToCoords(
            sf::Vector2i((int)center.x, (int)center.y), defaultView);
        sprite.setPosition(worldPos);
    }
    else
    {
        auto worldPos = entity->transform->GetWorldPosition();
        sprite.setPosition(worldPos.x, worldPos.y);
    }

    // Fixed on-screen size: scaling the icon by the entity's transform made it
    // huge for entities with big scales (e.g. a UI text scaled 109x59), and
    // it is a marker, not part of the entity's look.
    showIcon = texture != nullptr && !isUI && !entity->HasComponent<Sprite>();
    if (texture)
    {
        sf::RenderWindow &window = Engine::get().GetWindow();
        const float worldUnitsPerPixel = window.getView().getSize().x / static_cast<float>(window.getSize().x);
        const float scale = kIconPixels * worldUnitsPerPixel / static_cast<float>(texture->getSize().x);
        sprite.setScale(scale, scale);
    }
    sprite.setRotation(0.f);

    if (entity->HasComponentOfType<Collider>() &&
        entity->GetComponentOfType<Collider>()->editMode)
        return;

    // Hit detection
    bool mouseOver = false;
    if (isUI)
    {
        auto& ui = entity->GetComponent<UIRect>();
        mouseOver = ui.GetScreenRect().contains(mouseScreen);
    }
    else if (entity->HasComponent<Sprite>())
        mouseOver = entity->GetComponent<Sprite>().GetGlobalBounds().contains(mouseWorld);
    else
        mouseOver = sprite.getGlobalBounds().contains(mouseWorld);

    if (sf::Mouse::isButtonPressed(sf::Mouse::Left))
    {
        if (mouseOver &&
            (!Engine::get().DraggingEntity() ||
             Engine::get().GetDraggedEntity() == entity->GetName()))
        {
            if (!dragging && !pendingDrag)
            {
                GizmoSystem::get().SetSelectedEntity(entity);
                float currentTime = ImGui::GetTime();
                if (lastClickTime > 0.f && (currentTime - lastClickTime) < 0.3f)
                {
                    Engine::get().FocusOnEntity(entity);
                    lastClickTime = 0.f;
                }
                else
                    lastClickTime = currentTime;

                pendingDrag = true;
                dragTimer = 0.f;

                if (isUI)
                {
                    auto& ui = entity->GetComponent<UIRect>();
                    dragStartAnchorOffset = {ui.anchorOffset.x, ui.anchorOffset.y};
                    dragStartMousePos = mouseScreen; // now correctly mapped
                }
                else
                {
                    mouseRectOffset = mouseWorld - sf::Vector2f(
                        entity->transform->GetWorldPosition().x,
                        entity->transform->GetWorldPosition().y);
                }
            }

            if (pendingDrag)
            {
                dragTimer += dt;
                if (dragTimer >= dragDelay)
                {
                    Engine::get().TriggerDragging(entity->GetName());
                    Engine::get().ClearInspector();
                    entity->displayComponents = true;
                    Engine::get().GetManager()->SetSelectedEntity(entity);
                    dragging = true;
                    pendingDrag = false;
                }
            }
        }
    }
    else
    {
        Engine::get().TriggerDragging("");
        dragging = false;
        pendingDrag = false;
        dragTimer = 0.f;
    }

    if (dragging)
    {
        if (entity->HasComponent<Canvas>()) return;

        if (isUI)
        {
            auto& ui = entity->GetComponent<UIRect>();
            sf::Vector2f delta = mouseScreen - dragStartMousePos;
            ui.anchorOffset.x = dragStartAnchorOffset.x + delta.x;
            ui.anchorOffset.y = dragStartAnchorOffset.y + delta.y;
        }
        else
        {
            sf::Vector2f worldTarget = mouseWorld - mouseRectOffset;

            if (entity->transform->GetParent() != nullptr)
            {
                Vector2F parentWorld = entity->transform->GetParent()->GetWorldPosition();
                float parentRot = entity->transform->GetParent()->GetWorldRotation() * 3.14159f / 180.f;
                Vector2F parentScale = entity->transform->GetParent()->GetWorldScale();
                float dx = worldTarget.x - parentWorld.x;
                float dy = worldTarget.y - parentWorld.y;
                float cosR = cos(-parentRot);
                float sinR = sin(-parentRot);
                entity->transform->position = Vector2F(
                    (dx * cosR - dy * sinR) / parentScale.x,
                    (dx * sinR + dy * cosR) / parentScale.y);
            }
            else
            {
                entity->transform->position = Vector2F(worldTarget.x, worldTarget.y);
            }
        }
    }
}