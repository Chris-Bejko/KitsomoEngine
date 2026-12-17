#include "BusyCursor.h"

#include <SFML/Window/Cursor.hpp>
#include <SFML/Window/Window.hpp>

namespace
{
    int g_depth = 0;

    // SFML requires a cursor to outlive its use by the window, so these live
    // for the whole program. nullptr if the system has no such cursor.
    const sf::Cursor *SystemCursor(sf::Cursor::Type type)
    {
        static sf::Cursor wait, arrow;
        static const bool waitLoaded = wait.loadFromSystem(sf::Cursor::Wait);
        static const bool arrowLoaded = arrow.loadFromSystem(sf::Cursor::Arrow);
        if (type == sf::Cursor::Wait)
            return waitLoaded ? &wait : nullptr;
        return arrowLoaded ? &arrow : nullptr;
    }
}

BusyCursor::BusyCursor(sf::Window *window) : window(window)
{
    if (window == nullptr || g_depth++ > 0)
        return;
    if (const sf::Cursor *cursor = SystemCursor(sf::Cursor::Wait))
        window->setMouseCursor(*cursor);
}

BusyCursor::~BusyCursor()
{
    if (window == nullptr || --g_depth > 0)
        return;
    // Back to the arrow. ImGui-SFML only sets the cursor when ImGui's cursor
    // changes, so it would not undo the busy cursor by itself; the arrow is
    // what it shows over buttons and empty space, and it takes over again at
    // the next change (e.g. over a text field).
    if (const sf::Cursor *cursor = SystemCursor(sf::Cursor::Arrow))
        window->setMouseCursor(*cursor);
}
