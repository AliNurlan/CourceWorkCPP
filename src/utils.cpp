#include "utils.h"

// **stolen** from stackoverflow
//# Block of string functions
std::string trim(std::string text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r\n");
    return text.substr(first, last - first + 1);
}

std::string toLowerCase(std::string text) {
    transform(text.begin(), text.end(), text.begin(),
        [](unsigned char character) { return static_cast<char>(tolower(character)); });
    return text;
}