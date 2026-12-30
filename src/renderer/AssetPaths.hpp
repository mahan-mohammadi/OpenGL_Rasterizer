#pragma once

#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#ifdef __linux__
#include <unistd.h>
#endif

namespace AssetPaths
{
    inline std::filesystem::path executableDirectory()
    {
#ifdef __linux__
        std::vector<char> buf(4096, '\0');
        const ssize_t len = ::readlink("/proc/self/exe", buf.data(), buf.size() - 1);
        if (len > 0)
        {
            buf[static_cast<std::size_t>(len)] = '\0';
            return std::filesystem::path(buf.data()).parent_path();
        }
#endif
        return std::filesystem::current_path();
    }

    inline std::string resolveAssetDirectory(const std::string& cliOverride = "")
    {
        auto isValidAssetDir = [](const std::filesystem::path& p)
        {
            std::error_code ec;
            return !p.empty() && std::filesystem::is_directory(p / "shaders", ec);
        };

        if (!cliOverride.empty() && isValidAssetDir(cliOverride))
            return std::filesystem::absolute(cliOverride).string();

        if (const char* envDir = std::getenv("RENDERER_ASSET_DIR"))
        {
            if (isValidAssetDir(envDir))
                return std::filesystem::absolute(envDir).string();
        }

        const std::filesystem::path exeDir = executableDirectory();
        const std::filesystem::path candidates[] = {
            exeDir / "assets",
            exeDir / ".." / "assets",
            exeDir / ".." / "share" / "opengl_renderer" / "assets",
            std::filesystem::current_path() / "assets",
#ifdef RENDERER_ASSET_DIR
            std::filesystem::path(RENDERER_ASSET_DIR)
#endif
        };

        for (const auto& candidate : candidates)
        {
            if (isValidAssetDir(candidate))
                return std::filesystem::weakly_canonical(candidate).string();
        }

#ifdef RENDERER_ASSET_DIR
        return RENDERER_ASSET_DIR;
#else
        return (std::filesystem::current_path() / "assets").string();
#endif
    }
}
