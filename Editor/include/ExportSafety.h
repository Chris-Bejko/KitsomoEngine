#pragma once

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <system_error>

// Guards for the export output folder. The exporter deletes and recreates
// that folder on every export, so a bad path is destructive: the old default,
// "Build", resolved (case-insensitively on Windows) to the engine's own
// build/ folder, and an export wiped everything in it that wasn't locked.
//
// Two layers:
//  1. Never export into the engine or project root, a folder that contains
//     either of them, or their build/source/asset folders.
//  2. Only ever delete a folder the exporter created: each export writes a
//     marker file, and a non-empty folder without one is left alone. This
//     catches whatever layer 1 doesn't list.
namespace ExportSafety
{
    namespace fs = std::filesystem;

    // Written into every export folder.
    inline const char *kMarkerFile = ".kitsomo-export";

    // Absolute, normalised, lower-cased (Windows paths are case-insensitive).
    inline std::wstring Key(const fs::path &path)
    {
        std::error_code ec;
        fs::path p = fs::weakly_canonical(fs::absolute(path, ec), ec);
        std::wstring s = p.lexically_normal().generic_wstring();
        while (s.size() > 1 && s.back() == L'/')
            s.pop_back();
        std::transform(s.begin(), s.end(), s.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
        return s;
    }

    // `inner` is `outer` or somewhere below it.
    inline bool IsSameOrInside(const fs::path &inner, const fs::path &outer)
    {
        const std::wstring a = Key(inner);
        const std::wstring b = Key(outer);
        return a == b || (a.size() > b.size() && a.compare(0, b.size(), b) == 0 && a[b.size()] == L'/');
    }

    // Folders of the engine or a project that an export must never land in.
    inline const char *const kProtectedFolders[] = {
        "build", "out", "bin", "lib", "include", "Assets", "Generated", ".git", ".vs", "x64",
    };

    // True if the export may use `exportRoot`; otherwise explains why not.
    inline bool CheckLocation(const fs::path &exportRoot, const fs::path &engineRoot, const fs::path &projectRoot,
                              std::string &reason)
    {
        if (exportRoot.empty())
        {
            reason = "the output directory is empty";
            return false;
        }

        for (const fs::path &root : {engineRoot, projectRoot})
        {
            if (root.empty())
                continue;

            if (IsSameOrInside(root, exportRoot))
            {
                reason = "it is (or contains) the " + std::string(&root == &engineRoot ? "engine" : "project") +
                         " folder: " + fs::absolute(root).string();
                return false;
            }

            for (const char *name : kProtectedFolders)
            {
                if (IsSameOrInside(exportRoot, root / name))
                {
                    reason = "it is inside the " + std::string(&root == &engineRoot ? "engine's" : "project's") + " '" +
                             name + "' folder (" + fs::absolute(root / name).string() + ")";
                    return false;
                }
            }
        }
        return true;
    }

    // A folder an earlier export created (marker file, or the layout of
    // exports made before the marker existed).
    inline bool IsExportFolder(const fs::path &folder)
    {
        std::error_code ec;
        return fs::exists(folder / kMarkerFile, ec) || fs::exists(folder / "Generated" / "RuntimeMain.cpp", ec);
    }

    // True if `folder` may be deleted to make room for a fresh export:
    // it does not exist, is empty, or is a previous export.
    inline bool CanClear(const fs::path &folder, std::string &reason)
    {
        std::error_code ec;
        if (!fs::exists(folder, ec))
            return true;
        if (!fs::is_directory(folder, ec))
        {
            reason = "it is a file, not a folder";
            return false;
        }
        if (fs::is_empty(folder, ec) || IsExportFolder(folder))
            return true;

        reason = "the folder is not empty and was not created by an export (no " + std::string(kMarkerFile) +
                 " file). Choose an empty folder, or delete it yourself if you are sure";
        return false;
    }

    inline void WriteMarker(const fs::path &folder)
    {
        std::ofstream(folder / kMarkerFile) << "Created by the Kitsomo exporter. The whole folder is replaced on every export.\n";
    }
}
