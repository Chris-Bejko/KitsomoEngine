#pragma once
#include "Command.h"
#include "../Base/include/Entity.h"
#include "../Components/Transform.h"
#include "../DataClasses/include/Vector2.h"
#include "UIRect.h"

// Moves an entity. For a UI element that is its anchor offset (what the move
// gizmo edits; UIRect recomputes the transform from it every frame); for
// anything else, Transform::position. (It used to always write the
// transform, so undo/redo of a UI move did nothing.)
class MoveEntityCommand : public Command
{
public:
	MoveEntityCommand(Entity* entity, const Vector2F& fromPos, const Vector2F& toPos)
		: targetEntity(entity), startPosition(fromPos), endPosition(toPos)
	{
	}

	void Execute() override { Apply(endPosition); }
	void Undo() override { Apply(startPosition); }

	std::string GetDescription() const override
	{
		return "Move Entity";
	}

private:
	void Apply(const Vector2F& value)
	{
		if (!targetEntity)
			return;
		if (UIRect* rect = targetEntity->TryGetComponent<UIRect>())
			rect->anchorOffset = value;
		else if (Transform* transform = targetEntity->TryGetComponent<Transform>())
			transform->position = value;
	}

	Entity* targetEntity;
	Vector2F startPosition;
	Vector2F endPosition;
};
