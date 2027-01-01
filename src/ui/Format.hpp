#pragma once
#include <cstdint>
#include <string>

std::string formatBytes(std::uint64_t bytes);             ///< "78.1 MB"
std::string formatAmount(std::uint64_t done, std::uint64_t total);  ///< "43.0 of 78.1 MB"; total 0 = unknown
std::string formatTimeLeft(double seconds);               ///< "about 2 minutes left"
