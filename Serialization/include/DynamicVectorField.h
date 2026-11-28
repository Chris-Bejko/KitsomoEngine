#pragma once

#include <sstream>
#include <string>
#include <type_traits>
#include <vector>

#include "SerializedField.h"
#include "Vector2.h"

// std::vector<T> of int, float, bool, std::string or Vector2F, stored as a
// JSON array of typed elements (a Vector2F element is [x, y]).
template <typename T>
class DynamicVectorField : public SerializedField
{
    static_assert(std::is_same_v<T, int> || std::is_same_v<T, float> || std::is_same_v<T, bool> ||
                      std::is_same_v<T, std::string> || std::is_same_v<T, Vector2F>,
                  "DynamicVectorField supports std::vector of int, float, bool, std::string or Vector2F");

public:
    using Element = T;

    DynamicVectorField(const char *name, std::vector<T> *value) : SerializedField(name), value(value) {}

    // e.g. "list<int>", "list<vec2f>"
    const char *GetTypeName() const override
    {
        if constexpr (std::is_same_v<T, int>)
            return "list<int>";
        else if constexpr (std::is_same_v<T, float>)
            return "list<float>";
        else if constexpr (std::is_same_v<T, bool>)
            return "list<bool>";
        else if constexpr (std::is_same_v<T, std::string>)
            return "list<string>";
        else
            return "list<vec2f>";
    }

    json Serialize() const override
    {
        json out = json::array();
        for (const T &element : *value)
            out.push_back(WriteElement(element));
        return out;
    }

    bool Deserialize(const json &input) override
    {
        std::vector<T> parsed;

        if (input.is_array())
        {
            for (const json &element : input)
            {
                T item{};
                if (!ReadElement(element, item))
                    return RejectValue(input, "an array of matching elements");
                parsed.push_back(item);
            }
        }
        else if (input.is_string())
        {
            // Legacy v1: "a;b;c", Vector2F elements as "x|y".
            std::stringstream ss(input.get<std::string>());
            std::string token;
            while (std::getline(ss, token, ';'))
            {
                if (token.empty())
                    continue;
                T item{};
                if (!ReadLegacyElement(token, item))
                    return RejectValue(input, "a legacy ';'-separated list");
                parsed.push_back(item);
            }
        }
        else
        {
            return RejectValue(input, "an array");
        }

        *value = std::move(parsed);
        return true;
    }

    std::vector<T> *Values() { return value; }

private:
    static bool ReadElement(const json &v, T &out)
    {
        if constexpr (std::is_same_v<T, int>)
            return FieldJson::ReadInt(v, out);
        else if constexpr (std::is_same_v<T, float>)
            return FieldJson::ReadFloat(v, out);
        else if constexpr (std::is_same_v<T, bool>)
            return FieldJson::ReadBool(v, out);
        else if constexpr (std::is_same_v<T, std::string>)
            return FieldJson::ReadString(v, out);
        else
        {
            if (!v.is_array() || v.size() != 2)
                return false;
            return FieldJson::ReadFloat(v[0], out.x) && FieldJson::ReadFloat(v[1], out.y);
        }
    }

    static bool ReadLegacyElement(const std::string &token, T &out)
    {
        if constexpr (std::is_same_v<T, Vector2F>)
        {
            const auto bar = token.find('|');
            if (bar == std::string::npos)
                return false;
            return FieldJson::ReadFloat(json(token.substr(0, bar)), out.x) &&
                   FieldJson::ReadFloat(json(token.substr(bar + 1)), out.y);
        }
        else
        {
            return ReadElement(json(token), out);
        }
    }

    static json WriteElement(const T &v)
    {
        if constexpr (std::is_same_v<T, float>)
            return FieldJson::FromFloat(v);
        else if constexpr (std::is_same_v<T, Vector2F>)
            return json::array({FieldJson::FromFloat(v.x), FieldJson::FromFloat(v.y)});
        else
            return v;
    }

    std::vector<T> *value;
};
