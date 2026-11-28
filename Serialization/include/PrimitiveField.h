#pragma once

#include <string>

#include "SerializedField.h"

// int / unsigned / float / bool / string fields: a pointer to the member and
// a typed JSON value. Read rules (and legacy-string support) live in FieldJson.
template <typename T>
struct PrimitiveFieldTraits;

template <>
struct PrimitiveFieldTraits<int>
{
    static constexpr const char *typeName = "int";
    static bool Read(const nlohmann::json &v, int &out) { return FieldJson::ReadInt(v, out); }
    static nlohmann::json Write(int v) { return v; }
};

template <>
struct PrimitiveFieldTraits<unsigned int>
{
    static constexpr const char *typeName = "uint";
    static bool Read(const nlohmann::json &v, unsigned int &out) { return FieldJson::ReadUInt(v, out); }
    static nlohmann::json Write(unsigned int v) { return v; }
};

template <>
struct PrimitiveFieldTraits<float>
{
    static constexpr const char *typeName = "float";
    static bool Read(const nlohmann::json &v, float &out) { return FieldJson::ReadFloat(v, out); }
    static nlohmann::json Write(float v) { return FieldJson::FromFloat(v); }
};

template <>
struct PrimitiveFieldTraits<bool>
{
    static constexpr const char *typeName = "bool";
    static bool Read(const nlohmann::json &v, bool &out) { return FieldJson::ReadBool(v, out); }
    static nlohmann::json Write(bool v) { return v; }
};

template <>
struct PrimitiveFieldTraits<std::string>
{
    static constexpr const char *typeName = "string";
    static bool Read(const nlohmann::json &v, std::string &out) { return FieldJson::ReadString(v, out); }
    static nlohmann::json Write(const std::string &v) { return v; }
};

template <typename T>
class PrimitiveField : public SerializedField
{
public:
    using Traits = PrimitiveFieldTraits<T>;

    PrimitiveField(const char *name, T *value) : SerializedField(name), value(value) {}

    const char *GetTypeName() const override { return Traits::typeName; }

    json Serialize() const override { return Traits::Write(*value); }

    bool Deserialize(const json &input) override
    {
        T parsed{};
        if (!Traits::Read(input, parsed))
            return RejectValue(input, Traits::typeName);
        *value = parsed;
        return true;
    }

    T *Value() { return value; }

private:
    T *value;
};
