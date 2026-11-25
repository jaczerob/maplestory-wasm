#include "Runtime.h"

#include "../Util/NxFiles.h"
#include "nlnx/file.hpp"
#include "nlnx/nx.hpp"

#include <exception>
#include <fstream>

namespace jrc::bot
{
    namespace
    {
        std::string check_component(const std::filesystem::path& path, bool required)
        {
            std::error_code error;
            const auto status = std::filesystem::status(path, error);
            if (!required && status.type() == std::filesystem::file_type::not_found)
                return {};
            if (!std::filesystem::is_regular_file(status) || !std::ifstream(path, std::ios::binary))
                return "Missing or unreadable NX component: " + path.string();
            return {};
        }

        std::string check_archive(const std::filesystem::path& root, const char* name)
        {
            const auto stem = std::filesystem::path(name).stem().string();
            if (auto error = check_component(root / "shared" / (stem + ".meta"), true); !error.empty())
                return error;
            return check_component(root / "client" / (stem + ".media"), false);
        }
    }

    std::string load_assets(const std::filesystem::path& root)
    {
        if (!root.is_absolute())
            return "Asset root must be an absolute path.";

        if (auto error = check_archive(root, "Base.nx"); !error.empty())
            return error;

        for (const auto name : NxFiles::filenames)
            if (auto error = check_archive(root, name); !error.empty())
                return error;

        try
        {
            nl::file::set_asset_root(root);
            nl::nx::load_all();
            return {};
        }
        catch (const std::exception& error)
        {
            return error.what();
        }
    }
}
