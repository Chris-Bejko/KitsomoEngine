#pragma once
#include "Transform.h"
#include "Component.h"
#include <SFML/Graphics.hpp>

class Camera : public SerializableScript
{
public:
    bool Init() override final;

    // Applies the view after everything has moved this frame, so the
    // camera is never a frame behind what it follows (which shows as the
    // followed object jittering on screen).
    void lateUpdate(float dt) override final;

    // Centre on a position. Can be called any time during the frame; takes
    // effect in lateUpdate. Call it after moving the thing you follow.
    void Follow(sf::Vector2f target);

private:
    Transform* transform = nullptr;
    // Optional: followed automatically in lateUpdate.
    Handle<Transform> followTarget;

    sf::View view;

};
