#pragma once

#include <sstream>
#include <string>
#include <type_traits>

#include "SerializedField.h"
#include "Vector2.h"

// Vector2/3/4 of int or float, stored as a JSON array: [x, y] / [x, y, z].
template <typename T, typename Derived>
class MathVectorField : public SerializedField
{
public:
    static constexpr size_t Size = Derived::Size;
    using Element = T;

    MathVectorField(const char *name, VectorBase<T, Derived> *value) : SerializedField(name), value(value) {}

    // e.g. "vec2f", "vec3i"
    const char *GetTypeName() const override { return TypeNameFor(); }

    json Serialize() const override
    {
        json out = json::array();
        const T *data = Data();
        for (size_t i = 0; i < Size; ++i)
            out.push_back(WriteElement(data[i]));
        return out;
    }

    bool Deserialize(const json &input) override
    {
        T parsed[Size]{};

        if (input.is_array())
        {
            if (input.size() != Size)
                return RejectValue(input, ExpectedText());
            for (size_t i = 0; i < Size; ++i)
            {
                if (!ReadElement(input[i], parsed[i]))
                    return RejectValue(input, ExpectedText());
            }
        }
        else if (input.is_string())
        {
            // Legacy v1: "x|y"
            std::stringstream ss(input.get<std::string>());
            std::string token;
            size_t count = 0;
            while (std::getline(ss, token, '|'))
            {
                if (count >= Size || !ReadElement(json(token), parsed[count]))
                    return RejectValue(input, ExpectedText());
                ++count;
            }
            if (count != Size)
                return RejectValue(input, ExpectedText());
        }
        else
        {
            return RejectValue(input, ExpectedText());
        }

        T *data = Data();
        for (size_t i = 0; i < Size; ++i)
            data[i] = parsed[i];
        return true;
    }

    T *Data() { return reinterpret_cast<T *>(value); }
    const T *Data() const { return reinterpret_cast<const T *>(value); }

private:
    static_assert(std::is_same_v<T, int> || std::is_same_v<T, float>,
                  "MathVectorField supports int and float vectors");

    static bool ReadElement(const json &v, T &out)
    {
        if constexpr (std::is_same_v<T, int>)
            return FieldJson::ReadInt(v, out);
        else
            return FieldJson::ReadFloat(v, out);
    }

    static json WriteElement(T v)
    {
        if constexpr (std::is_same_v<T, float>)
            return FieldJson::FromFloat(v);
        else
            return v;
    }

    static const char *TypeNameFor()
    {
        constexpr bool isFloat = std::is_same_v<T, float>;
        if constexpr (Size == 2)
            return isFloat ? "vec2f" : "vec2i";
        else if constexpr (Size == 3)
            return isFloat ? "vec3f" : "vec3i";
        else
            return isFloat ? "vec4f" : "vec4i";
    }

    static const char *ExpectedText()
    {
        if constexpr (Size == 2)
            return "an array of 2 numbers";
        else if constexpr (Size == 3)
            return "an array of 3 numbers";
        else
            return "an array of 4 numbers";
    }

    VectorBase<T, Derived> *value;
};
