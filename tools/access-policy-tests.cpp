#include "app/AccessPolicy.h"
#include "app/DiscordPresenceProtocol.h"

#include <cstdlib>
#include <iostream>
#include <string>
#include <unordered_set>

namespace {

int gChecks = 0;

void Expect(bool condition, const char* message) {
    ++gChecks;
    if (!condition) {
        std::cerr << "FAIL: " << message << "\n";
        std::exit(1);
    }
}

}  // namespace

int main() {
    using namespace rs::app;

    // 1. Discord ID normalization
    Expect(NormalizeAccessDiscordId("881605268725702687") == "881605268725702687", "valid discord id");
    Expect(NormalizeAccessDiscordId("  881605268725702687 \n") == "881605268725702687", "trimmed discord id");
    Expect(NormalizeAccessDiscordId("12345").empty(), "short discord id rejected");
    Expect(NormalizeAccessDiscordId("88160526872570268a").empty(), "non-numeric discord id rejected");

    // 2. Epic ID normalization
    Expect(NormalizeAccessEpicId("0123456789ABCDEF0123456789abcdef") == "0123456789abcdef0123456789abcdef", "uppercase epic id normalized");
    Expect(NormalizeAccessEpicId("Epic|0123456789ABCDEF0123456789abcdef|0") == "0123456789abcdef0123456789abcdef", "Epic|id|0 normalized");
    Expect(NormalizeAccessEpicId("epic|0123456789abcdef0123456789abcdef/0") == "0123456789abcdef0123456789abcdef", "epic|id/0 normalized");
    Expect(NormalizeAccessEpicId("not-an-epic-id").empty(), "invalid epic id rejected");

    // 3. Steam ID normalization
    Expect(NormalizeAccessSteamId("76561198000000001") == "76561198000000001", "valid steam64");
    Expect(NormalizeAccessSteamId("Steam|76561198000000001|0") == "76561198000000001", "Steam|id|0 normalized");
    Expect(NormalizeAccessSteamId("7656119800000000").empty(), "short steam64 rejected");
    Expect(NormalizeAccessSteamId("12345678901234567").empty(), "wrong steam64 prefix rejected");

    // 4. Cross-platform SHA-256 parity with Cloudflare Worker (access_bans.js)
    Expect(ComputeAccessBanHash("discord", "881605268725702687") ==
               "7b58301e0cf9107203ce74422491da7ad7add9c9a4d9ef47c7e54f9dc8bfacb0",
           "discord hash matches worker");
    Expect(ComputeAccessBanHash("epic", "0123456789abcdef0123456789abcdef") ==
               "2e30d9f1d80eb25ca4a66891dde511500e3a587bd1aa78220d5c118cd32dc2d9",
           "epic hash matches worker");
    Expect(ComputeAccessBanHash("steam", "76561198000000001") ==
               "2a6c0e588a134df4d8ee9187f8b29a93abd27655805ee65b0b7202b38bcb075a",
           "steam hash matches worker");
    Expect(ComputeAccessBanHash("discord", "").empty(), "empty id produces empty hash");

    // 5. Ban hash JSON parsing
    std::unordered_set<std::string> parsed;
    Expect(ParseAccessBanHashesJson(
               R"({"version":1,"count":2,"hashes":["7B58301E0CF9107203CE74422491DA7AD7ADD9C9A4D9EF47C7E54F9DC8BFACB0","not-a-hash","2e30d9f1d80eb25ca4a66891dde511500e3a587bd1aa78220d5c118cd32dc2d9"]})",
               parsed),
           "valid policy json parses");
    Expect(parsed.size() == 2, "only valid 64-hex hashes kept");
    Expect(parsed.count("7b58301e0cf9107203ce74422491da7ad7add9c9a4d9ef47c7e54f9dc8bfacb0") == 1, "uppercase hash lowercased");
    Expect(!ParseAccessBanHashesJson(R"({"version":2,"hashes":[]})", parsed), "unsupported version rejected");
    Expect(!ParseAccessBanHashesJson("not json", parsed), "malformed json rejected");

    // 6. Discord IPC READY extraction
    Expect(ExtractPresenceReadyUserId(R"({"cmd":"DISPATCH","evt":"READY","data":{"user":{"id":"881605268725702687"}}})") ==
               "881605268725702687",
           "extracts READY discord user id");
    Expect(ExtractPresenceReadyUserId(R"({"cmd":"DISPATCH","evt":"ERROR","data":{"message":"nope"}})").empty(),
           "ignores ERROR payload");
    Expect(ExtractPresenceReadyUserId("not json").empty(), "ignores invalid payload");

    std::cout << "PASS: " << gChecks << " access policy checks passed.\n";
    return 0;
}
