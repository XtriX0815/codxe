#include "pch.h"
#include "image_loader.h"
#include "image/xenos_texture.h"

namespace iw5
{
namespace mp
{
namespace
{
// GfxImage on IW5 TU24 (same layout as IW4 TU6, checked in a RAM dump: 112 bytes, name at +108)
union GfxTextureIW5
{
    D3DBaseTexture basemap;
    D3DTexture map;
};

struct GfxImageStreamDataIW5
{
    unsigned short width, height;
    unsigned int pixelSize;
};

struct GfxImageIW5
{
    GfxTextureIW5 texture;
    int format;
    unsigned char mapType, semantic, category;
    int cardMemory;
    unsigned short width, height, depth;
    unsigned char levelCount, cached;
    unsigned char *pixels;
    GfxImageStreamDataIW5 streams[4];
    const char *name;
};
static_assert(sizeof(GfxImageIW5) == 112, "GfxImage size mismatch");
static_assert(offsetof(GfxImageIW5, format) == 52, "GfxImage::format offset mismatch");
static_assert(offsetof(GfxImageIW5, mapType) == 56, "GfxImage::mapType offset mismatch");
static_assert(offsetof(GfxImageIW5, cardMemory) == 60, "GfxImage::cardMemory offset mismatch");
static_assert(offsetof(GfxImageIW5, width) == 64, "GfxImage::width offset mismatch");
static_assert(offsetof(GfxImageIW5, pixels) == 72, "GfxImage::pixels offset mismatch");
static_assert(offsetof(GfxImageIW5, name) == 108, "GfxImage::name offset mismatch");

const unsigned char MAPTYPE_2D = 3;
const DWORD DDS_MAX_FILE_SIZE = 8 * 1024 * 1024;
const DWORD CACHE_REFRESH_MS = 10000;

Detour DB_LinkXAssetEntry_Detour;

// ---------------------------------------------------------------------------
// Small text log next to the images, so problems can be read without a debugger
// ---------------------------------------------------------------------------
void Log(const char *format, ...)
{
    const std::string path = Config::ResolveModPath("images\\image_loader.log");
    if (path.empty())
        return;

    char line[512];
    va_list args;
    va_start(args, format);
    _vsnprintf_s(line, sizeof(line), _TRUNCATE, format, args);
    va_end(args);

    FILE *file = fopen(path.c_str(), "at");
    if (!file)
        return;
    fprintf(file, "%s\n", line);
    fclose(file);
    DbgPrint("[codxe][IW5][ImageLoader] %s\n", line);
}

const char *FormatName(uint32_t format)
{
    switch (format)
    {
    case GPUTEXTUREFORMAT_DXT1:
        return "DXT1";
    case GPUTEXTUREFORMAT_DXT2_3:
        return "DXT3";
    case GPUTEXTUREFORMAT_DXT4_5:
        return "DXT5";
    case GPUTEXTUREFORMAT_DXN:
        return "DXN (ATI2)";
    default:
        return "unsupported";
    }
}

// ---------------------------------------------------------------------------
// Which DDS files exist (read once and refreshed every few seconds, not per image)
// ---------------------------------------------------------------------------
std::set<std::string> g_ddsFiles;
std::string g_ddsFilesMod;
DWORD g_ddsFilesTime = 0;
bool g_ddsFilesValid = false;

std::string ToLower(const char *text)
{
    std::string result = text ? text : "";
    for (size_t i = 0; i < result.size(); ++i)
        result[i] = static_cast<char>(tolower(static_cast<unsigned char>(result[i])));
    return result;
}

void RefreshDDSList()
{
    const char *mod = Config::GetActiveMod();
    const DWORD now = GetTickCount();
    if (g_ddsFilesValid && g_ddsFilesMod == mod && now - g_ddsFilesTime < CACHE_REFRESH_MS)
        return;

    g_ddsFiles.clear();
    g_ddsFilesMod = mod;
    g_ddsFilesTime = now;
    g_ddsFilesValid = true;

    const std::string pattern = Config::ResolveModPath("images\\*.dds");
    if (pattern.empty())
        return;

    WIN32_FIND_DATAA data;
    HANDLE search = FindFirstFileA(pattern.c_str(), &data);
    if (search == INVALID_HANDLE_VALUE)
        return;
    do
    {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
        {
            std::string name = ToLower(data.cFileName);
            if (name.size() > 4)
                g_ddsFiles.insert(name.substr(0, name.size() - 4));
        }
    } while (FindNextFileA(search, &data));
    FindClose(search);
}

// ---------------------------------------------------------------------------
// DDS file (read into physical memory: the process heap is small on these titles)
// ---------------------------------------------------------------------------
struct DDSFile
{
    unsigned char *buffer;
    DWORD size;
    uint32_t width, height, mipCount, gpuFormat;
    unsigned char *data;
    DWORD dataSize;

    DDSFile() : buffer(nullptr), size(0), width(0), height(0), mipCount(0), gpuFormat(0), data(nullptr), dataSize(0)
    {
    }
    ~DDSFile()
    {
        if (buffer)
            XPhysicalFree(buffer);
    }
};

uint32_t ReadLE32(const unsigned char *p)
{
    return static_cast<uint32_t>(p[0]) | (static_cast<uint32_t>(p[1]) << 8) | (static_cast<uint32_t>(p[2]) << 16) |
           (static_cast<uint32_t>(p[3]) << 24);
}

bool LoadDDS(const std::string &path, DDSFile &dds, const char **error)
{
    HANDLE file = CreateFileA(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
    {
        *error = "file could not be opened";
        return false;
    }

    DWORD high = 0;
    const DWORD size = GetFileSize(file, &high);
    if (high || size < 128 || size > DDS_MAX_FILE_SIZE)
    {
        CloseHandle(file);
        *error = "file is empty or too big (max 8 MB)";
        return false;
    }

    dds.buffer = static_cast<unsigned char *>(XPhysicalAlloc(size, MAXULONG_PTR, 0, PAGE_READWRITE));
    if (!dds.buffer)
    {
        CloseHandle(file);
        *error = "not enough memory";
        return false;
    }

    DWORD read = 0;
    const bool ok = ReadFile(file, dds.buffer, size, &read, nullptr) && read == size;
    CloseHandle(file);
    if (!ok)
    {
        *error = "file could not be read";
        return false;
    }
    dds.size = size;

    const unsigned char *h = dds.buffer;
    if (memcmp(h, "DDS ", 4) != 0 || ReadLE32(h + 4) != 124 || ReadLE32(h + 76) != 32)
    {
        *error = "not a DDS file";
        return false;
    }

    dds.height = ReadLE32(h + 12);
    dds.width = ReadLE32(h + 16);
    dds.mipCount = max(1u, ReadLE32(h + 28));
    const uint32_t pfFlags = ReadLE32(h + 80);
    const uint32_t fourCC = ReadLE32(h + 84);
    const uint32_t caps2 = ReadLE32(h + 112);

    if (caps2 & 0x200)
    {
        *error = "cube maps are not supported";
        return false;
    }
    if (!(pfFlags & 0x4))
    {
        *error = "DDS must be compressed (DXT1, DXT3, DXT5 or ATI2)";
        return false;
    }

    if (fourCC == MAKEFOURCC('D', 'X', 'T', '1'))
        dds.gpuFormat = GPUTEXTUREFORMAT_DXT1;
    else if (fourCC == MAKEFOURCC('D', 'X', 'T', '3'))
        dds.gpuFormat = GPUTEXTUREFORMAT_DXT2_3;
    else if (fourCC == MAKEFOURCC('D', 'X', 'T', '5'))
        dds.gpuFormat = GPUTEXTUREFORMAT_DXT4_5;
    else if (fourCC == MAKEFOURCC('A', 'T', 'I', '2'))
        dds.gpuFormat = GPUTEXTUREFORMAT_DXN;
    else
    {
        *error = "DDS compression must be DXT1, DXT3, DXT5 or ATI2";
        return false;
    }

    dds.data = dds.buffer + 128;
    dds.dataSize = size - 128;
    return true;
}

void FlushRange(unsigned char *data, uint32_t size)
{
    for (uint32_t offset = 0; offset < size; offset += 128)
        __dcbf(0, data + offset);
}

// ---------------------------------------------------------------------------
// Replacement (2D images that are fully in memory)
// ---------------------------------------------------------------------------
void ReplaceImage(GfxImageIW5 *image)
{
    if (!image || !image->name || !image->name[0])
        return;

    RefreshDDSList();
    const std::string key = ToLower(image->name);
    if (g_ddsFiles.find(key) == g_ddsFiles.end())
        return;

    D3DBaseTexture *texture = &image->texture.basemap;
    const uint32_t format = texture->Format.DataFormat;
    const uint32_t width = image->width;
    const uint32_t height = image->height;

    if (image->mapType != MAPTYPE_2D)
    {
        Log("%s: SKIPPED - only normal 2D images can be replaced", image->name);
        return;
    }
    if (image->streams[0].pixelSize != 0)
    {
        Log("%s: SKIPPED - this image is streamed from the disc and cannot be replaced", image->name);
        return;
    }

    std::string fileName = image->name;
    fileName += ".dds";
    const std::string path = Config::ResolveModPath(filesystem::JoinPath("images", fileName.c_str()).c_str());

    DDSFile dds;
    const char *error = "";
    if (!LoadDDS(path, dds, &error))
    {
        Log("%s: FAILED - %s", image->name, error);
        return;
    }

    if (dds.width != width || dds.height != height || dds.gpuFormat != format)
    {
        Log("%s: FAILED - game image is %ux%u %s, DDS is %ux%u %s", image->name, width, height, FormatName(format),
            dds.width, dds.height, FormatName(dds.gpuFormat));
        return;
    }

    const uint32_t levelCount = image::xenos_texture::GetTextureLevelCount(texture);
    const uint32_t mipTailBase =
        texture->Format.PackedMips != 0 ? image::xenos_texture::GetMipTailBaseLevel(width, height) : levelCount;
    const uint32_t replaceLevels = max(1u, min(min(levelCount, dds.mipCount), mipTailBase));

    // Enough data in the DDS?
    uint32_t needed = 0;
    for (uint32_t level = 0; level < replaceLevels; ++level)
        needed += image::xenos_texture::CalculateLinearLevelSize(width, height, level, format);
    if (needed == 0 || dds.dataSize < needed)
    {
        Log("%s: FAILED - DDS has too little data (have %u, need %u)", image->name, dds.dataSize, needed);
        return;
    }

    // Does it fit into the memory of the game image?
    uint32_t textureBytes = image::xenos_texture::CalculateBaseSize(texture, width, height, 1u);
    for (uint32_t level = 1; level < replaceLevels; ++level)
        textureBytes += image::xenos_texture::CalculateTiledLevelSize(width, height, level, format, 0u);
    if (image->cardMemory > 0 && textureBytes > static_cast<uint32_t>(image->cardMemory))
    {
        Log("%s: FAILED - replacement does not fit (have %d bytes, need %u)", image->name, image->cardMemory,
            textureBytes);
        return;
    }

    unsigned char *base = image::xenos_texture::GetTextureBase(texture, image->pixels);
    unsigned char *mipBase =
        base ? image::xenos_texture::GetTextureMipBase(texture, base, width, height, format, 1u) : nullptr;
    if (!base || (replaceLevels > 1 && !mipBase))
    {
        Log("%s: FAILED - image has no pixel memory", image->name);
        return;
    }

    uint32_t offset = 0;
    for (uint32_t level = 0; level < replaceLevels; ++level)
    {
        const uint32_t rowPitch = image::xenos_texture::CalculateLinearRowPitch(width, level, format);
        const uint32_t linearSize = image::xenos_texture::CalculateLinearLevelSize(width, height, level, format);
        const uint32_t tiledSize =
            image::xenos_texture::CalculateTiledLevelSize(width, height, level, format, texture->Format.Pitch);
        if (!rowPitch || !linearSize || !tiledSize)
        {
            Log("%s: FAILED - unsupported layout at mip level %u", image->name, level);
            return;
        }

        unsigned char *source = dds.data + offset;
        image::xenos_texture::ApplyGpuEndian(source, linearSize, static_cast<GPUENDIAN>(texture->Format.Endian));

        unsigned char *destination =
            level == 0 ? base
                       : mipBase + image::xenos_texture::CalculateMipLevelOffset(width, height, level, format, 1u);
        if (!image::xenos_texture::TileTextureLevel(width, height, level, format, texture->Format.Pitch, destination,
                                                    tiledSize, source, linearSize, rowPitch))
        {
            Log("%s: FAILED - could not convert mip level %u", image->name, level);
            return;
        }
        FlushRange(destination, tiledSize);
        offset += linearSize;
    }
    __sync();

    Log("%s: REPLACED (%ux%u %s, %u mip level(s))", image->name, width, height, FormatName(format), replaceLevels);
}

XAssetEntry *DB_LinkXAssetEntry_Hook(XAssetType type, XAssetHeader *header)
{
    XAssetEntry *entry = DB_LinkXAssetEntry_Detour.GetOriginal<DB_LinkXAssetEntry_t>()(type, header);

    // Only when a mod is active and has an images folder with DDS files
    if (type == ASSET_TYPE_IMAGE && entry && Config::GetActiveMod()[0])
        ReplaceImage(*reinterpret_cast<GfxImageIW5 **>(&entry->asset.header));

    return entry;
}
} // namespace

ImageLoader::ImageLoader()
{
    DB_LinkXAssetEntry_Detour = Detour(DB_LinkXAssetEntry, DB_LinkXAssetEntry_Hook);
    DB_LinkXAssetEntry_Detour.Install();
}
} // namespace mp
} // namespace iw5
