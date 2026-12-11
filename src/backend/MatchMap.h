#pragma once
#include <filesystem>
#include <string>
#include <utility>
#include <vector>

namespace rs::backend {

struct MatchMapSettings {
    bool enabled = false;
    std::string donor = "Stadium_P.upk";
};

struct MatchMapOption {
    std::string label;
    std::string file;
};

// Map Merge: the field of one arena with the surroundings of another, played
// on every standard Soccar arena (online included). It shares the Match Map
// session, so only one of the two can be enabled at a time.
struct MapMergeSettings {
    bool enabled = false;
    std::string field = "Stadium_P.upk";
    std::string background = "NeoTokyo_Standard_P.upk";
};

MatchMapSettings LoadMatchMap();
bool SaveMatchMap(const MatchMapSettings& settings, std::string& error);
MapMergeSettings LoadMapMerge();
bool SaveMapMerge(const MapMergeSettings& settings, std::string& error);
std::vector<MatchMapOption> DiscoverMatchMaps(const std::filesystem::path& gameRoot);
std::string MatchMapLabel(const std::string& donorFile);
bool MatchMapSessionActive();
std::pair<bool, std::string> PrepareMatchMap(const std::filesystem::path& game,
                                             const std::filesystem::path& assets);
std::pair<bool, std::string> RestoreMatchMap(const std::filesystem::path& assets,
                                             const std::filesystem::path& game = {});

}  // namespace rs::backend
