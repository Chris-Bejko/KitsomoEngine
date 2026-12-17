#include "AssetRefField.h"

SerializedField::json AssetRefField::Serialize() const
{
    return asset ? asset->GetPath() : std::string();
}

bool AssetRefField::Deserialize(const json &input)
{
    if (!asset)
        return false;

    if (input.is_null())
    {
        asset->SetPath("");
        return true;
    }

    if (!input.is_string())
        return RejectValue(input, "an asset path string");

    asset->SetPath(input.get<std::string>());
    return true;
}
