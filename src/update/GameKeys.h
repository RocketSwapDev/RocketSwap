#pragma once

// Rocket League package keys are not shipped in git. RocketSwap downloads them
// from the project's data host, checks them against the update signing key
// (kGameKeysFormat in UpdateSignature.h), keeps a verified copy and writes it
// where the helper programs read their keys.

#include <filesystem>
#include <string>

namespace rs::update {

struct GameKeysResult {
    bool ok = false;
    std::string message;  // For the user when !ok; a short status otherwise.
};

// Makes sure the helpers under |assets| have verified game keys. Downloads new
// keys when the host has a newer signed version, at most once every 30
// minutes. Works offline once keys have been downloaded. Thread-safe.
GameKeysResult EnsureGameKeys(const std::filesystem::path& assets);

}  // namespace rs::update
