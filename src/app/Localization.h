#pragma once

#include <string>
#include <vector>

namespace rs::app {

void SetLanguage(int index);
int CurrentLanguage();
const char* Tr(const char* english);
const std::vector<std::string>& LanguageNames();

struct GameLanguageOption {
    std::string code;   // Empty = Launcher default; otherwise 3-letter UE3 code (INT, FRA, DEU, ...)
    std::string label;
};
const std::vector<GameLanguageOption>& GameLanguageOptions();
bool IsValidGameLanguageCode(const std::string& code);

}  // namespace rs::app
