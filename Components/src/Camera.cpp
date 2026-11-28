#include "Camera.h"
#include "Engine.h"
#include "ComponentRegistry.h"

DECLARE_COMPONENT_RULES(Camera, false)
REGISTER_COMPONENT(Camera)
REGISTER_SERIALIZABLE_COMPONENT(Camera)

bool Camera::Init()
{
    const auto windowSize = Engine::get().GetWindow().getSize();

    view.setSize(
        static_cast<float>(windowSize.x),
        static_cast<float>(windowSize.y));

    transform = &entity->GetComponent<Transform>();
    Field("FollowTarget", followTarget);
    return true;
}

void Camera::lateUpdate(float dt)
{
    if (Transform *target = followTarget.Get())
    {
        const Vector2F position = target->GetWorldPosition();
        view.setCenter(position.x, position.y);
    }
    Engine::get().SetView(view);
}

void Camera::Follow(sf::Vector2f position)
{
	view.setCenter(position.x, position.y);
}
