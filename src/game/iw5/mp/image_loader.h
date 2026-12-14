#pragma once

#include "pch.h"

namespace iw5
{
namespace mp
{
// Replaces game images with DDS files from the active mod:
//   codxe:\mods\<mod>\images\<image name>.dds
// The DDS must have the same size and compression (DXT1/DXT3/DXT5/DXN) as the game image.
// Results (replaced / why not) are written to codxe:\mods\<mod>\images\image_loader.log
class ImageLoader : public Module
{
  public:
    ImageLoader();
};
} // namespace mp
} // namespace iw5
