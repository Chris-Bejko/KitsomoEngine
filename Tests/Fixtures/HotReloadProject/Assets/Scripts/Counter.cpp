#include "Counter.h"

static const int kStep = 1;

bool Counter::Init()
{
	Field("ticks", ticks);
	return true;
}

void Counter::update(float)
{
	ticks += kStep;
}
