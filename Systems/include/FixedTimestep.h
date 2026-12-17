#pragma once

#include <algorithm>
#include <cmath>

// Fixed-timestep accumulator ("Fix Your Timestep"). Each frame, Advance()
// adds the frame time and returns how many fixed steps to run. Physics then
// runs at exactly `step` seconds per tick regardless of frame rate.
class FixedTimestep
{
public:
    explicit FixedTimestep(float step = 1.f / 60.f, int maxStepsPerFrame = 5)
        : step(step), maxStepsPerFrame(maxStepsPerFrame)
    {
    }

    // Returns the number of fixed steps to run this frame (0..maxStepsPerFrame).
    // If more were due, the backlog is dropped so a slow frame cannot cause an
    // ever-growing catch-up ("spiral of death"); the game slows down instead.
    int Advance(float frameDt)
    {
        if (frameDt > 0.f)
            accumulator += frameDt;

        int steps = 0;
        while (accumulator >= step && steps < maxStepsPerFrame)
        {
            accumulator -= step;
            ++steps;
        }

        if (accumulator >= step)
            accumulator = std::fmod(accumulator, step);

        return steps;
    }

    // 0..1: how far the current frame is between the last step and the next.
    float Alpha() const
    {
        return step > 0.f ? std::clamp(accumulator / step, 0.f, 1.f) : 1.f;
    }

    void Reset() { accumulator = 0.f; }

    float GetStep() const { return step; }

    // Ignored unless > 0.
    void SetStep(float seconds)
    {
        if (seconds > 0.f)
            step = seconds;
    }

private:
    float step;
    int maxStepsPerFrame;
    float accumulator = 0.f;
};
