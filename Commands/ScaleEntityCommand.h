#pragma once
#include "Command.h"
#include "Entity.h"
#include "Transform.h"
#include "UIRect.h"
#include "Vector2.h"

// Resizes an entity. For a UI element that is its rect size (UIRect::sizeDelta,
// what the scale gizmo edits); for anything else, Transform::scale. (It used
// to always write Transform::scale, so resizing a UI element copied the rect
// size into the transform's scale and undo did nothing.)
class ScaleEntityCommand : public Command
{
public:
	ScaleEntityCommand(Entity* entity, const Vector2F& fromScale, const Vector2F& toScale)
		: targetEntity(entity), startScale(fromScale), endScale(toScale)
	{
	}

	void Execute() override { Apply(endScale); }
	void Undo() override { Apply(startScale); }

	std::string GetDescription() const override
	{
		return "Scale Entity";
	}

private:
	void Apply(const Vector2F& value)
	{
		if (!targetEntity)
			return;
		if (UIRect* rect = targetEntity->TryGetComponent<UIRect>())
			rect->sizeDelta = value;
		else if (Transform* transform = targetEntity->TryGetComponent<Transform>())
			transform->scale = value;
	}

	Entity* targetEntity;
	Vector2F startScale;
	Vector2F endScale;
};
