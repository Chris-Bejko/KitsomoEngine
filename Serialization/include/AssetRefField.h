#pragma once

#include "AssetReference.h"
#include "SerializedField.h"

// Texture / Audio / Prefab / ... reference, stored as its project path.
class AssetRefField : public SerializedField
{
public:
    AssetRefField(const char *name, AssetReference *asset) : SerializedField(name), asset(asset) {}

    const char *GetTypeName() const override { return "asset"; }

    json Serialize() const override;
    bool Deserialize(const json &input) override;

    AssetReference *Get() { return asset; }

private:
    AssetReference *asset;
};
