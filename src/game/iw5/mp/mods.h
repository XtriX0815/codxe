#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// Mod switcher on the (normally greyed out) STORE entry of the Multiplayer menu.
// Pressing A cycles through: no mod -> the folders in codxe:\mods -> no mod ...
// The choice is saved to codxe.json and is used from the next match on.
class ModSwitcher : public Module
{
  public:
    ModSwitcher();
};

// Keeps the STORE text up to date, called every UI frame
void ModSwitcher_Frame();
} // namespace mp
} // namespace iw5
