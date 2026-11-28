#pragma once

// Typed JSON <-> value helpers shared by the serialized fields.
//
// Every Read* accepts the typed form written by scene format v2 *and* the
// legacy v1 form, where every value was stored as a string ("5", "0.5",
// "1"). Strings are parsed strictly: "5x" or "" is a failure, not 5 or 0, so
// typos and type changes are reported instead of silently zeroing a value.

#include <charconv>
#include <cmath>
#include <cstdint>
#include <limits>
#include <string>
#include <system_error>

#include "nlohmann/json.hpp"

namespace FieldJson
{
    using json = nlohmann::json;

    inline std::string Trim(const std::string &s)
    {
        const auto begin = s.find_first_not_of(" \t\r\n");
        if (begin == std::string::npos)
            return "";
        const auto end = s.find_last_not_of(" \t\r\n");
        return s.substr(begin, end - begin + 1);
    }

    // Whole-string parse; anything left over (or nothing parsed) fails.
    template <typename T>
    inline bool ParseNumber(const std::string &text, T &out)
    {
        const std::string s = Trim(text);
        if (s.empty())
            return false;

        const char *first = s.data();
        const char *last = s.data() + s.size();
        if (*first == '+') // from_chars rejects a leading '+'
            ++first;

        T parsed{};
        const auto result = std::from_chars(first, last, parsed);
        if (result.ec != std::errc() || result.ptr != last)
            return false;

        out = parsed;
        return true;
    }

    inline bool ReadInt(const json &v, int &out)
    {
        if (v.is_number_integer())
        {
            const auto n = v.get<std::int64_t>();
            if (n < std::numeric_limits<int>::min() || n > std::numeric_limits<int>::max())
                return false;
            out = static_cast<int>(n);
            return true;
        }
        if (v.is_number_float())
        {
            const double d = v.get<double>();
            if (!std::isfinite(d) || d != std::floor(d) || d < std::numeric_limits<int>::min() ||
                d > std::numeric_limits<int>::max())
                return false;
            out = static_cast<int>(d);
            return true;
        }
        if (v.is_boolean())
        {
            out = v.get<bool>() ? 1 : 0;
            return true;
        }
        if (v.is_string())
            return ParseNumber(v.get<std::string>(), out);
        return false;
    }

    inline bool ReadUInt(const json &v, unsigned int &out)
    {
        if (v.is_number_unsigned() || v.is_number_integer())
        {
            const auto n = v.get<std::int64_t>();
            if (n < 0 || n > static_cast<std::int64_t>(std::numeric_limits<unsigned int>::max()))
                return false;
            out = static_cast<unsigned int>(n);
            return true;
        }
        if (v.is_number_float())
        {
            const double d = v.get<double>();
            if (!std::isfinite(d) || d != std::floor(d) || d < 0 ||
                d > std::numeric_limits<unsigned int>::max())
                return false;
            out = static_cast<unsigned int>(d);
            return true;
        }
        if (v.is_string())
        {
            const std::string s = Trim(v.get<std::string>());
            if (!s.empty() && s[0] == '-')
                return false;
            return ParseNumber(s, out);
        }
        return false;
    }

    inline bool ReadFloat(const json &v, float &out)
    {
        if (v.is_number())
        {
            out = static_cast<float>(v.get<double>());
            return true;
        }
        if (v.is_string())
            return ParseNumber(v.get<std::string>(), out);
        return false;
    }

    inline bool ReadBool(const json &v, bool &out)
    {
        if (v.is_boolean())
        {
            out = v.get<bool>();
            return true;
        }
        if (v.is_number_integer())
        {
            out = v.get<std::int64_t>() != 0;
            return true;
        }
        if (v.is_string())
        {
            const std::string s = Trim(v.get<std::string>());
            if (s == "1" || s == "true" || s == "True")
            {
                out = true;
                return true;
            }
            if (s == "0" || s == "false" || s == "False")
            {
                out = false;
                return true;
            }
        }
        return false;
    }

    inline bool ReadString(const json &v, std::string &out)
    {
        if (v.is_string())
        {
            out = v.get<std::string>();
            return true;
        }
        // v1 loader turned non-string JSON into text; keep accepting that.
        if (v.is_number() || v.is_boolean())
        {
            out = v.dump();
            return true;
        }
        return false;
    }

    // Floats as the shortest text that round-trips (0.05f -> 0.05, not
    // 0.05000000074505806), so scene files stay readable and diff cleanly.
    inline json FromFloat(float value)
    {
        if (!std::isfinite(value))
            return 0.0;

        char buffer[64];
        const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value);
        if (result.ec != std::errc())
            return static_cast<double>(value);

        double asDouble = 0.0;
        std::from_chars(buffer, result.ptr, asDouble);
        return asDouble;
    }

    // Human-readable JSON type, for warnings.
    inline const char *TypeOf(const json &v)
    {
        return v.type_name();
    }
}
