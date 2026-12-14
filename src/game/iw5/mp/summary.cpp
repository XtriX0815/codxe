#include "pch.h"
#include "summary.h"
#include "gsc.h"

namespace iw5
{
namespace mp
{
namespace
{
const int UI_MAX_OPEN_MENUS = 16;

Detour Menu_Paint_Detour;
Detour Menu_HandleKey_Detour;

const char *MenuName(const void *menu)
{
    if (!menu)
        return nullptr;
    return *reinterpret_cast<const char *const *>(reinterpret_cast<const char *>(menu) + 4);
}

bool IsMenuOpen(const void *dc, const char *name)
{
    if (!dc)
        return false;

    const char *base = reinterpret_cast<const char *>(dc);
    const int count = *reinterpret_cast<const int *>(base + UI_CONTEXT_OPEN_MENU_COUNT);
    if (count <= 0 || count > UI_MAX_OPEN_MENUS)
        return false;

    const void *const *stack = reinterpret_cast<const void *const *>(base + UI_CONTEXT_MENU_STACK);
    for (int i = 0; i < count; ++i)
    {
        const char *menuName = MenuName(stack[i]);
        if (menuName && _stricmp(menuName, name) == 0)
            return true;
    }
    return false;
}

bool IsSummaryOpen(const void *dc)
{
    return IsMenuOpen(dc, "popup_summary");
}

// Only after a match started by "nextmatch" (map voting); a normal end of a match looks as usual
bool IsVotingSummary(const void *dc)
{
    return NextMatch_IsPending() && IsSummaryOpen(dc);
}


// Keys that close the summary (or run a menu action). Page switching (bumpers, d-pad, stick) stays possible.
bool IsCloseKey(int key)
{
    switch (key)
    {
    case 1:   // A
    case 2:   // B
    case 13:  // Enter
    case 14:  // Start
    case 15:  // Back
    case 27:  // Escape
    case 191: // second "accept" key used by the menus
        return true;
    default:
        return false;
    }
}

bool Menu_Paint_Hook(void *dc, void *menu)
{
    // Hide the System Link lobby while the summary window is open on top of it
    const char *name = MenuName(menu);
    if (name && _stricmp(name, "menu_systemlink") == 0 && IsVotingSummary(dc))
        return false;

    return Menu_Paint_Detour.GetOriginal<Menu_Paint_t>()(dc, menu);
}

void Menu_HandleKey_Hook(void *dc, void *menu, int key, int down)
{
    // The next match is about to start: keep the summary open until the map loads
    // Unlock messages (new emblem, title, weapon ...) can always be closed
    const char *keyMenu = MenuName(menu);
    const bool unlockPage = keyMenu && _strnicmp(keyMenu, "page_unlocks", 12) == 0;
    if (down && IsCloseKey(key) && !unlockPage && IsVotingSummary(dc))
        return;

    Menu_HandleKey_Detour.GetOriginal<Menu_HandleKey_t>()(dc, menu, key, down);
}
} // namespace

bool SummaryScreen_IsOpen(int localClientNum)
{
    if (localClientNum < 0 || localClientNum > 3)
        return false;
    const void *dc = reinterpret_cast<const void *>(UI_INFO_ARRAY + localClientNum * UI_CONTEXT_SIZE);
    return IsVotingSummary(dc);
}

SummaryScreen::SummaryScreen()
{
    Menu_Paint_Detour = Detour(Menu_Paint, Menu_Paint_Hook);
    Menu_Paint_Detour.Install();

    Menu_HandleKey_Detour = Detour(Menu_HandleKey, Menu_HandleKey_Hook);
    Menu_HandleKey_Detour.Install();
}
} // namespace mp
} // namespace iw5
