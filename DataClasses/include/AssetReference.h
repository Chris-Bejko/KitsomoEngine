#pragma once

#include <filesystem>
#include <string>

class AssetReference
{
public:
    AssetReference() = default;
    explicit AssetReference(const std::string& path);
    virtual ~AssetReference() = default;

    AssetReference(const AssetReference&) = default;
    AssetReference& operator=(const AssetReference&) = default;

    AssetReference(AssetReference&&) noexcept = default;
    AssetReference& operator=(AssetReference&&) noexcept = default;

    // Accepts an absolute path (drag & drop) or a project-relative one and
    // stores it in the portable form (see ToStoredPath).
    void SetPath(const std::string& assetPath);

    const std::string& GetPath() const;

    bool HasPath() const;

    std::string GetName() const;


    // ---- Paths ------------------------------------------------------------
    //
    // Asset paths are stored relative to the project ("Assets/Textures/a.png",
    // forward slashes), so scenes and prefabs work wherever the project or an
    // exported game is. Relative paths resolve against the open project (in
    // an exported game: the game's folder).

    // Set by SceneManager when a project opens ("" when none is open).
    static void SetProjectRoot(const std::filesystem::path& root);
    static const std::filesystem::path& GetProjectRoot();

    // Any path -> the stored form:
    //   inside the project            -> relative to it
    //   absolute, elsewhere (an old file saved on another PC, a moved or
    //   exported project)             -> from its "Assets" folder on
    //   no "Assets" folder in it      -> unchanged (it can't be made portable)
    static std::string ToStoredPath(const std::string& anyPath);

    // Runtime resource management.
    virtual bool Load() = 0;
    virtual void Unload() = 0;
    virtual bool IsLoaded() const = 0;

protected:
    static std::filesystem::path ResolvePath(
        const std::string& projectRelativePath);

    std::string path;
};