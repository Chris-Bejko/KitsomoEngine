#include "AssetReference.h"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <vector>

namespace
{
    std::filesystem::path &ProjectRootStorage()
    {
        static std::filesystem::path root;
        return root;
    }

    bool IsAssetsFolder(const std::filesystem::path &component)
    {
        std::string name = component.string();
        std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return name == "assets";
    }

    // `path` is inside `folder` (both absolute, lexically normal).
    bool IsInside(const std::filesystem::path &path, const std::filesystem::path &folder, std::filesystem::path &relative)
    {
        if (folder.empty())
            return false;
        relative = path.lexically_relative(folder);
        return !relative.empty() && *relative.begin() != "..";
    }

    // Scenes and prefabs saved on Windows can hold "Assets\a.png" or
    // "C:\...\Assets\a.png". On other platforms a backslash is not a
    // separator and a drive letter does not make a path absolute, so read
    // both the Windows way: the drive letter becomes the root.
    std::filesystem::path ParseStoredPath(const std::string &anyPath, bool &foreignAbsolute)
    {
        foreignAbsolute = false;
#ifdef _WIN32
        return std::filesystem::path(anyPath);
#else
        std::string portable = anyPath;
        std::replace(portable.begin(), portable.end(), '\\', '/');
        if (portable.size() >= 3 && std::isalpha(static_cast<unsigned char>(portable[0])) && portable[1] == ':' &&
            portable[2] == '/')
        {
            foreignAbsolute = true;
            portable.erase(0, 2);
        }
        return std::filesystem::path(portable);
#endif
    }
}

void AssetReference::SetProjectRoot(const std::filesystem::path &root)
{
    ProjectRootStorage() = root.empty() ? std::filesystem::path() : std::filesystem::absolute(root).lexically_normal();
}

const std::filesystem::path &AssetReference::GetProjectRoot()
{
    return ProjectRootStorage();
}

std::string AssetReference::ToStoredPath(const std::string &anyPath)
{
    if (anyPath.empty())
        return {};

    bool foreignAbsolute = false;
    const std::filesystem::path path = ParseStoredPath(anyPath, foreignAbsolute).lexically_normal();
    if (!path.is_absolute())
        return path.generic_string();

    const std::filesystem::path &projectRoot = GetProjectRoot();
    std::filesystem::path relative;
    if (IsInside(path, projectRoot, relative))
        return relative.generic_string();

    // Absolute but not in this project: keep it from an "Assets" folder on.
    // Prefer the last "Assets" whose file exists in this project, else the
    // last one (a project path can itself contain a folder named Assets).
    std::vector<std::filesystem::path> components(path.begin(), path.end());
    std::string fallback;
    for (size_t i = components.size(); i-- > 0;)
    {
        if (!IsAssetsFolder(components[i]))
            continue;
        std::filesystem::path candidate;
        for (size_t j = i; j < components.size(); ++j)
            candidate /= components[j];
        if (fallback.empty())
            fallback = candidate.generic_string();
        std::error_code ec;
        if (!projectRoot.empty() && std::filesystem::exists(projectRoot / candidate, ec))
            return candidate.generic_string();
    }
    if (!fallback.empty())
        return fallback;
    // A path from another OS that we can't make portable: keep it as written.
    return foreignAbsolute ? anyPath : path.string();
}

std::filesystem::path AssetReference::ResolvePath(
    const std::string& projectRelativePath)
{
    if (projectRelativePath.empty())
        return {};

    std::filesystem::path path(projectRelativePath);

    if (path.is_absolute())
        return path;

    // Relative to the project (it used to be the working directory, which in
    // the editor is the engine, not the project).
    const std::filesystem::path &projectRoot = GetProjectRoot();
    return (projectRoot.empty() ? std::filesystem::current_path() : projectRoot) / path;
}

AssetReference::AssetReference(const std::string& path)
    : path(ToStoredPath(path))
{
}

void AssetReference::SetPath(const std::string& newPath)
{
    Unload();

    path = ToStoredPath(newPath);

    if (!path.empty())
        Load();
}

const std::string& AssetReference::GetPath() const
{
    return path;
}

std::string AssetReference::GetName() const
{
    if (path.empty())
        return {};

    return std::filesystem::path(path).filename().string();
}

bool AssetReference::HasPath() const
{
    return !path.empty();
}