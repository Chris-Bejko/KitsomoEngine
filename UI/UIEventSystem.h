#pragma once
#include <vector>
#include <set>
#include <string> 

class UIButton;

class UIEventSystem
{
public:
    static UIEventSystem &get();

    void Update();
    void Register(UIButton* button);
    void Unregister(UIButton* button);
    void Clear();

private:
    UIEventSystem() = default;
    std::vector<std::string> registeredGUIDs;
    std::set<UIButton*> hoveredButtons;
};