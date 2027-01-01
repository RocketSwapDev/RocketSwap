#include "backend/RankLaunchConfig.h"
#include <stdexcept>
#include <iostream>
int main() {
    auto check=[](bool condition){if(!condition)throw std::runtime_error("Launch configuration regression");};
    using rs::backend::RankDisplayRequested;
    check(RankDisplayRequested("0\t10\t22\t3\t-1\t0"));
    check(RankDisplayRequested("0\t10\t22\t3\t-1\t10"));
    check(!RankDisplayRequested("0\t10\t22\t3\t-1\t11"));
    check(RankDisplayRequested("0\t10\t22\t3\t8"));
    check(RankDisplayRequested("0\t10\t22\t3\t7"));
    check(RankDisplayRequested("1\t10\t22\t3\t-1"));
    check(RankDisplayRequested("1\t10\t22\t3"));
    check(!RankDisplayRequested("0\t10\t22\t3\t-1"));
    check(!RankDisplayRequested("0\t10\t22\t3"));
    check(!RankDisplayRequested("0\t10\t22\t3\t99"));
    check(!RankDisplayRequested("invalid"));
    using rs::backend::RankLaunchLine;
    const std::string both = "1\t10\t22\t3\t8\t10";
    check(!RankDisplayRequested(RankLaunchLine(both, true, true)));
    check(RankLaunchLine(both, true, false) == "0\t10\t22\t3\t8\t10");
    check(RankDisplayRequested(RankLaunchLine(both, true, false)));
    check(RankLaunchLine(both, false, true) == "1\t10\t22\t3\t-1\t-1");
    check(RankLaunchLine(both, false, false) == both);
    check(RankLaunchLine("1\t10\t22\t3", false, false) == "1\t10\t22\t3\t-1\t-1");
    check(RankLaunchLine("1\t10\t22\t3\t8", false, false) == "1\t10\t22\t3\t8\t-1");
    check(RankLaunchLine("", true, true).empty());
    std::cout << "PASS: SSL and GC launch without rank spoofing; Original and legacy settings handled.\n";
}
