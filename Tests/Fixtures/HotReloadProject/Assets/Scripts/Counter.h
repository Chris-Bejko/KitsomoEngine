#pragma once

#include "SerializableScript.h"

// Fixture for the hot reload integration test: counts up by kStep (see
// Counter.cpp) every frame. The test rewrites kStep and reloads.
class Counter : public SerializableScript
{
public:
	bool Init() override;
	void update(float dt) override;

private:
	int ticks = 0;
};
