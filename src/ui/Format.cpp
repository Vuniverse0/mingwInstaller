#include "Format.hpp"

#include <cmath>
#include <cstdio>

namespace {
struct Unit {
    double size;
    const char* name;
};

Unit unitFor(std::uint64_t bytes)
{
    if (bytes >= 1ull << 30) return {double(1ull << 30), "GB"};
    if (bytes >= 1ull << 20) return {double(1ull << 20), "MB"};
    return {1024.0, "KB"};
}

std::string number(std::uint64_t bytes, const Unit& unit)
{
    char text[32];
    const double value = double(bytes) / unit.size;
    std::snprintf(text, sizeof text, value >= 100 ? "%.0f" : "%.1f", value);
    return text;
}
}

std::string formatBytes(std::uint64_t bytes)
{
    const Unit unit = unitFor(bytes);
    return number(bytes, unit) + " " + unit.name;
}

std::string formatAmount(std::uint64_t done, std::uint64_t total)
{
    if (total == 0) return formatBytes(done);
    const Unit unit = unitFor(total);
    return number(done, unit) + " of " + number(total, unit) + " " + unit.name;
}

std::string formatTimeLeft(double seconds)
{
    if (seconds < 5) return "a few seconds left";
    if (seconds < 55) return "about " + std::to_string(static_cast<int>(std::ceil(seconds / 5)) * 5) + " seconds left";
    const int minutes = static_cast<int>(std::lround(seconds / 60));
    if (minutes <= 1) return "about 1 minute left";
    if (minutes < 60) return "about " + std::to_string(minutes) + " minutes left";
    return "more than an hour left";
}
