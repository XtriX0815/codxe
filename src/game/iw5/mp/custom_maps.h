#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// Placeholder for custom maps: the unused "GET MORE MAPS" row at the top of the Bonus Maps list
// (pseudo map "more_maps", Xbox LIVE marketplace only) is renamed to "CUSTOM MAPS".
class CustomMapsPlaceholder : public Module
{
  public:
    CustomMapsPlaceholder();
};

// Keeps the texts up to date, called every UI frame
void CustomMapsPlaceholder_Frame();
} // namespace mp
} // namespace iw5
