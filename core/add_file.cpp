#include <filesystem>
#include <iostream>
#include "add_file.h"
#include "../repository/repository.h"

namespace fs = std::filesystem;

bool addPath(const std::string &path)
{
    try
    {
        fs::path p(path);

        if (!fs::exists(p))
        {
            std::cerr << "fatal: pathspec '" << path << "' did not match any files\n";
            return false;
        }

        // Single file → stage directly
        if (fs::is_regular_file(p))
        {
            return addFile(p.string());
        }

        // Directory → walk recursively
        for (const auto &entry : fs::recursive_directory_iterator(p))
        {
            if (entry.is_regular_file())
            {
                // Skip .jit directory itself
                fs::path p = entry.path();

                // If any path component is ".jit", skip
                bool inside_jit = false;
                for (const auto &part : p)
                {
                    if (part == ".jit")
                    {
                        inside_jit = true;
                        break;
                    }
                }

                if (inside_jit)
                    continue;
                addFile(entry.path().string());
            }
        }

        return true;
    }
    catch (const std::exception &e)
    {
        std::cerr << e.what() << std::endl;
        return false;
    }
}
