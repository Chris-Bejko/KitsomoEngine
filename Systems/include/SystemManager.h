#pragma once

#include "System.h"
#include <vector>
#include <memory>

class SystemsManager
{
public:
    SystemsManager() = default;
    ~SystemsManager() = default;
    // Takes ownership.
    void AddSystem(std::unique_ptr<System> system);
    void AddSystem(System* system); // takes ownership of a raw `new`
    void Update();

    static SystemsManager& get();

private:
    std::vector<std::unique_ptr<System>> systems;
};