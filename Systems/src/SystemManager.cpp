#include "SystemManager.h"


void SystemsManager::AddSystem(std::unique_ptr<System> system)
{
    if (system)
        systems.emplace_back(std::move(system));
}

void SystemsManager::AddSystem(System* system)
{
    AddSystem(std::unique_ptr<System>(system));
}

void SystemsManager::Update()
{
    for (auto& system : systems)
    {
        system->Update();
    }
}

SystemsManager& SystemsManager::get()
{
    static SystemsManager instance;
    return instance;
}