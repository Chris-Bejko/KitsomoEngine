#pragma once

namespace sf
{
    class Window;
}

// Shows the system "busy" cursor over `window` while it is in scope, for work
// that blocks the main loop (compiling scripts, hot reload, export): the
// window doesn't redraw meanwhile, so this is the sign that it is working.
//
//     {
//         BusyCursor busy(&window);
//         DoSomethingSlow();
//     } // arrow again
//
// Nests: only the outermost one changes the cursor. A null window does nothing
// (headless runs).
class BusyCursor
{
public:
    explicit BusyCursor(sf::Window *window);
    ~BusyCursor();

    BusyCursor(const BusyCursor &) = delete;
    BusyCursor &operator=(const BusyCursor &) = delete;

private:
    sf::Window *window;
};
