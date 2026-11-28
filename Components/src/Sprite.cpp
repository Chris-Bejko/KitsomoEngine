#include "Sprite.h"

#include "BoxCollider.h"
#include "CommandHistory.h"
#include "Commands/MoveEntityCommand.h"
#include "ComponentRegistry.h"
#include "Engine.h"
#include "GizmoSystem.h"
#include "ImguiHandler.h"
#include "Logger.h"
#include "Rigidbody.h"

DECLARE_COMPONENT_RULES(Sprite, false)
REGISTER_COMPONENT(Sprite)
REGISTER_SERIALIZABLE_COMPONENT(Sprite)

Sprite::Sprite(
    std::string texturePath,
    int renderOrder,
    Color color)
{
    _texture.SetPath(texturePath);

    ColorID = color.SerializeColor();

    sprite.setColor(color.GetColorEnum());

    SetRenderOrder(renderOrder);
}

bool Sprite::Init()
{
    Field("Texture", _texture);
    Field("ColorID", ColorID);
    Field("renderOrder", renderOrder);

    RefreshColor();

    return true;
}

void Sprite::RefreshColor()
{
    if (ColorID == lastColorID)
        return;

    Color color;
    color.SetColor(ColorID);

    sprite.setColor(color.GetColorEnum());

    lastColorID = ColorID;
}

void Sprite::OnFieldChanged(
    const std::string &fieldName)
{
    if (fieldName == "ColorID")
    {
        RefreshColor();
    }
}

void Sprite::draw()
{
    SyncTransform();

    // Optional render interpolation for physics bodies: draw between the last
    // two physics positions so motion is smooth above the 60 Hz physics rate.
    // Only the drawn pose changes; the sprite is put back afterwards so bounds
    // queries keep seeing the real physics position.
    if (entity && Engine::get().IsPlaying())
    {
        if (auto *rb = entity->TryGetComponent<Rigidbody>())
        {
            Vector2F drawPos;
            if (rb->GetInterpolatedPosition(Engine::get().GetFixedAlpha(), drawPos))
            {
                const sf::Vector2f realPos = sprite.getPosition();
                sprite.setPosition(drawPos.x, drawPos.y);
                Engine::get().Draw(this);
                sprite.setPosition(realPos);
                return;
            }
        }
    }

    Engine::get().Draw(this);
}

void Sprite::SyncTransform()
{
    if (entity == nullptr || entity->transform == nullptr)
        return;

    auto worldPos = entity->transform->GetWorldPosition();
    auto worldRot = entity->transform->GetWorldRotation();
    auto worldScale = entity->transform->GetWorldScale();

    sprite.setPosition(worldPos.x, worldPos.y);
    sprite.setRotation(worldRot);
    sprite.setScale(worldScale.x, worldScale.y);
}

void Sprite::update(float dt)
{
    UpdateSprite();
    RefreshColor();

    if (entity == nullptr)
        return;

    if (texture != nullptr)
        sprite.setTexture(*texture);

    SyncTransform();
}

void Sprite::updateEngine(float dt)
{
    update(dt);
}

int Sprite::GetHeight()
{
    return height;
}

int Sprite::GetWidth()
{
    return width;
}

sf::Vector2f Sprite::GetScale()
{
    return sprite.getScale();
}

sf::FloatRect Sprite::GetGlobalBounds()
{
    SyncTransform();
    return sprite.getGlobalBounds();
}

sf::FloatRect Sprite::TranslateHitbox(
    sf::FloatRect &hitbox)
{
    SyncTransform();
    return sprite.getTransform().transformRect(hitbox);
}

sf::Vector2f Sprite::GetPosition()
{
    return sprite.getPosition();
}

sf::Vector2f Sprite::GetOrigin()
{
    return texture ? static_cast<sf::Vector2f>(texture->getSize()) / 2.f : sf::Vector2f();
}

sf::Sprite Sprite::GetSprite()
{
    return sprite;
}

void Sprite::SetColor(const sf::Color &color)
{
    sprite.setColor(color);
}

void Sprite::SetColor(Color color)
{
    ColorID = color.SerializeColor();

    if (entity != nullptr && entity->GetName().find("Bullet") != std::string::npos)
    {
        LOG_DEBUG("Setting bullet color to: ", ColorID);
    }

    sprite.setColor(color.GetColorEnum());

    lastColorID = ColorID;
}
void Sprite::UpdateSprite()
{
    if (!_texture.IsLoaded())
    {
        sprite = sf::Sprite();
        return;
    }

    sf::Texture* tex = _texture.GetTexture();

    if (!tex)
    {
        sprite = sf::Sprite();
        return;
    }

    
    width = static_cast<int>(tex->getSize().x);
    height = static_cast<int>(tex->getSize().y);

    sprite.setOrigin(
        static_cast<sf::Vector2f>(tex->getSize()) / 2.f);
    sprite.setTexture(*tex, true);
}
void Sprite::SetOrigin(
    const Vector2F &origin)
{
    sprite.setOrigin(
        sf::Vector2f(origin.x, origin.y));
}

sf::Vector2f Sprite::GetRotation()
{
    return sf::Vector2f();
}

bool Sprite::isMouseOver(
    const sf::Sprite &sprite,
    int mouseX,
    int mouseY)
{
    return sprite.getGlobalBounds().contains(static_cast<float>(mouseX), static_cast<float>(mouseY));
}

int Sprite::RenderOrder()
{
    return renderOrder;
}

void Sprite::SetRenderOrder(int i)
{
    renderOrder = i;
}