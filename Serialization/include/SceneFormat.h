#pragma once

#include <functional>
#include <string>
#include <vector>

#include "nlohmann/json.hpp"

// On-disk layout of .scene and .prefab files, and upgrades between versions.
//
//   v1  (legacy)  [ {entity}, {entity}, ... ]             every field value a string
//   v2  (current) { "format": "KitsomoScene", "version": 2,
//                   "entities": [ {entity}, ... ] }        typed field values
//
// To change the format: bump kCurrentVersion and append one migration to
// Migrations() that upgrades a root of version (N-1) to N. Loading then runs
// every step from the file's version up to the current one, so files from
// any older version keep working. Files from a NEWER version are refused,
// rather than half-read and then overwritten with data loss on save.
//
// v1 -> v2 only changes the wrapper: the fields themselves still accept the
// old string values (see FieldJson), and are written typed on the next save.
namespace SceneFormat
{
    using json = nlohmann::json;

    constexpr int kCurrentVersion = 2;
    constexpr const char *kFormatName = "KitsomoScene";

    // Root object for the current version around an array of entities.
    inline json Wrap(json entities)
    {
        return json{{"format", kFormatName}, {"version", kCurrentVersion}, {"entities", std::move(entities)}};
    }

    // Version of a parsed file root, or -1 if it is not a scene file.
    inline int VersionOf(const json &root)
    {
        if (root.is_array())
            return 1; // v1: bare array, no header
        if (root.is_object())
        {
            if (root.contains("format") && root["format"] != kFormatName)
                return -1;
            auto version = root.find("version");
            if (version != root.end() && version->is_number_integer())
                return version->get<int>();
            // A single bare entity object (very old prefab files).
            if (root.contains("components") || root.contains("name"))
                return 1;
        }
        return -1;
    }

    using Migration = std::function<void(json &root)>;

    // Migrations()[i] upgrades a root from version i+1 to i+2.
    inline const std::vector<Migration> &Migrations()
    {
        static const std::vector<Migration> migrations = {
            // v1 -> v2: wrap the entity array (or a lone entity) in the header.
            [](json &root)
            {
                json entities = root.is_array() ? root : json::array({root});
                root = json{{"format", kFormatName}, {"version", 2}, {"entities", std::move(entities)}};
            },
        };
        return migrations;
    }

    // Upgrades `root` in place to kCurrentVersion. On failure leaves it
    // untouched, returns false and explains why in `error`.
    inline bool Migrate(json &root, std::string &error)
    {
        const int version = VersionOf(root);

        if (version < 1)
        {
            error = "not a scene/prefab file (unrecognized layout)";
            return false;
        }
        if (version > kCurrentVersion)
        {
            error = "file is format version " + std::to_string(version) + ", but this engine reads up to version " +
                    std::to_string(kCurrentVersion) + ". It was saved by a newer engine.";
            return false;
        }

        json upgraded = root;
        for (int v = version; v < kCurrentVersion; ++v)
            Migrations()[static_cast<size_t>(v - 1)](upgraded);

        if (!upgraded.contains("entities") || !upgraded["entities"].is_array())
        {
            error = "file has no \"entities\" array";
            return false;
        }

        root = std::move(upgraded);
        return true;
    }
}
