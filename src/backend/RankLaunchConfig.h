#pragma once
#include <sstream>
#include <string>

namespace rs::backend {
inline bool RankDisplayRequested(const std::string& line) {
    std::istringstream in(line);
    int enabled=0, playlist=0, tier=0, mmr=0, reward=-1, wins=-1;
    if (!(in >> enabled >> playlist >> tier >> mmr)) return false;
    in >> reward;
    in >> wins;
    return enabled == 1 || (reward >= 0 && reward <= 8) || (wins >= 0 && wins <= 10);
}
// What is left for the launch helper. Menus that were prepared to read their
// ranks or season rewards from RocketSwap need nothing written into them.
inline std::string RankLaunchLine(const std::string& line, bool liveRanks, bool liveRewards) {
    std::istringstream in(line);
    int enabled=0, playlist=0, tier=0, mmr=0, reward=-1, wins=-1;
    if (!(in >> enabled >> playlist >> tier >> mmr)) return line;
    if (!(in >> reward)) reward = -1;
    if (!(in >> wins)) wins = -1;
    if (liveRanks) enabled = 0;
    if (liveRewards) reward = wins = -1;
    std::ostringstream out;
    out << enabled << '\t' << playlist << '\t' << tier << '\t' << mmr << '\t' << reward << '\t' << wins;
    return out.str();
}
}
