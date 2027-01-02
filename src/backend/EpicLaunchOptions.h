#pragma once
#include <algorithm>
#include <cctype>
#include <optional>
#include <string>
#include <utility>
#include <vector>

// Rocket League's launch options ("Additional Command Line") inside Epic's own settings file.
// Works on the file's text only, and leaves every other line exactly as it is.
namespace rs::epic_options {
// Rocket League in Epic's catalog, the same on every PC.
inline constexpr char kGame[] = "9773aa1aa54f4f7b80e44bef04986cea:530145df28a24424923f5828cc9031a1:Sugar_";
inline constexpr char kFlag[] = "-noeac";

// The two lines as Epic wrote them. Not there when the player never used launch options.
struct Options {
    std::optional<std::string> enabled, commands;
    bool operator==(const Options&) const = default;
};

inline bool Same(const std::string& a, const std::string& b) {
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) { return std::tolower(x) == std::tolower(y); });
}
inline std::string Trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r\n");
    return first == std::string::npos ? std::string{} : text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
}

namespace detail {
inline std::vector<std::string> Lines(const std::string& text) {
    std::vector<std::string> lines;
    for (size_t at = 0; at < text.size();) {
        const auto end = text.find('\n', at);
        const auto next = end == std::string::npos ? text.size() : end + 1;
        lines.push_back(text.substr(at, next - at)); at = next;
    }
    return lines;
}
// The lines below the account's header. Both are 0 when it has no settings yet.
inline std::pair<size_t, size_t> Section(const std::vector<std::string>& lines, const std::string& account) {
    for (size_t i = 0; i < lines.size(); ++i) {
        if (!Same(Trim(lines[i]), "[" + account + "_Settings]")) continue;
        size_t end = i + 1;
        while (end < lines.size() && Trim(lines[end]).rfind('[', 0) != 0) ++end;
        return {i + 1, end};
    }
    return {0, 0};
}
inline size_t Find(const std::vector<std::string>& lines, size_t first, size_t last, const std::string& key) {
    for (; first < last; ++first) {
        const auto cut = lines[first].find('=');
        if (cut != std::string::npos && Same(Trim(lines[first].substr(0, cut)), key)) break;
    }
    return first;
}
// Where -noeac stands on its own, or npos.
inline size_t Flag(const std::string& commands) {
    const std::string flag = kFlag;
    const auto edge = [](char c) { return c == ' ' || c == '\t' || c == '"'; };
    for (size_t i = 0; i + flag.size() <= commands.size(); ++i)
        if (Same(commands.substr(i, flag.size()), flag) && (i == 0 || edge(commands[i - 1])) &&
            (i + flag.size() == commands.size() || edge(commands[i + flag.size()]))) return i;
    return std::string::npos;
}
}  // namespace detail

inline Options Read(const std::string& text, const std::string& account) {
    const auto lines = detail::Lines(text);
    const auto [first, last] = detail::Section(lines, account);
    const auto value = [&](const char* name) -> std::optional<std::string> {
        const auto at = detail::Find(lines, first, last, std::string(kGame) + name);
        if (at == last) return std::nullopt;
        return Trim(lines[at].substr(lines[at].find('=') + 1));
    };
    return {value("AdditionalCommandsEnabled"), value("AdditionalCommands")};
}

inline std::string Write(const std::string& text, const std::string& account, const Options& options) {
    auto lines = detail::Lines(text);
    const std::string end = text.find("\r\n") != std::string::npos ? "\r\n" : "\n";
    auto [first, last] = detail::Section(lines, account);
    if (!first) {
        if (options == Options{}) return text;
        if (!lines.empty() && lines.back().back() != '\n') lines.back() += end;
        if (!lines.empty() && !Trim(lines.back()).empty()) lines.push_back(end);
        lines.push_back("[" + account + "_Settings]" + end);
        first = last = lines.size();
        lines.push_back(end);
    }
    const std::pair<const char*, const std::optional<std::string>&> values[] = {
        {"AdditionalCommandsEnabled", options.enabled}, {"AdditionalCommands", options.commands}};
    for (const auto& [name, value] : values) {
        const auto key = std::string(kGame) + name;
        auto at = detail::Find(lines, first, last, key);
        if (at != last) { lines.erase(lines.begin() + at); --last; }
        else while (at > first && Trim(lines[at - 1]).empty()) --at;
        if (value) { lines.insert(lines.begin() + at, key + "=" + *value + end); ++last; }
    }
    if (std::all_of(lines.begin() + first, lines.begin() + last, [](const std::string& line) { return Trim(line).empty(); }))
        lines.erase(lines.begin() + first - 1, lines.begin() + last);
    std::string out;
    for (const auto& line : lines) out += line;
    return out;
}

inline bool WithoutAntiCheat(const Options& options) {
    return options.enabled && Same(*options.enabled, "True") && options.commands && detail::Flag(*options.commands) != std::string::npos;
}
inline Options AddFlag(const Options& options) {
    const bool used = options.enabled && Same(*options.enabled, "True") && options.commands && !options.commands->empty();
    if (used && detail::Flag(*options.commands) != std::string::npos) return options;
    std::string commands = kFlag;
    // Epic puts quotes around options that start with one.
    if (used) commands = options.commands->front() == '"' ? "\"" + commands + " " + options.commands->substr(1) : commands + " " + *options.commands;
    return {"True", commands};
}
inline Options TakeFlag(Options options) {
    if (!options.commands) return options;
    auto& commands = *options.commands;
    for (size_t at; (at = detail::Flag(commands)) != std::string::npos;) {
        const size_t length = std::string(kFlag).size();
        if (at + length < commands.size() && commands[at + length] == ' ') commands.erase(at, length + 1);
        else if (at > 0 && commands[at - 1] == ' ') commands.erase(at - 1, length + 1);
        else commands.erase(at, length);
    }
    if (Trim(commands).empty() || commands == "\"\"") return {};
    return options;
}
}  // namespace rs::epic_options
