#pragma once
#include <array>

#include "ui/theme/Icons.h"

namespace rs::ui::plugins {
enum class ToolCategory { Visuals = 1, Gameplay = 2, Utility = 3 };
struct Tool {
    const char* label;
    const char* description;
    ToolCategory category;
    icons::Icon icon;
    const char* aliases = "";
};
// Indices match the feature handlers in MiscellaneousPage::Draw.
inline constexpr std::array tools{
    Tool{"Arena Colors", "Set the colors for the blue and orange teams.", ToolCategory::Visuals, icons::Icon::Palette},
    Tool{"Car Colors", "Customize your garage color palette.", ToolCategory::Visuals, icons::Icon::PaintBucket},
    Tool{"Ping Spoof", "Configure ping display and view diagnostics.", ToolCategory::Utility, icons::Icon::Speedometer,
         "latency"},
    Tool{"Profile Pictures", "Set your local profile picture.", ToolCategory::Visuals, icons::Icon::User,
         "avatar pfp"},
    Tool{"Performance", "Configure the FPS and frame-time display.", ToolCategory::Utility, icons::Icon::Cpu,
         "fps counter frame time"},
    Tool{"Underglow", "Configure underglow and brightness.", ToolCategory::Visuals, icons::Icon::Sparkle},
    Tool{"Lobby", "Choose an arena for the main menu.", ToolCategory::Visuals, icons::Icon::Image,
         "main menu background"},
    Tool{"Camera", "Adjust extended camera ranges.", ToolCategory::Gameplay, icons::Icon::Camera,
         "fov field of view distance height angle"},
    Tool{"Custom Sounds", "Manage replacement sound effects.", ToolCategory::Utility, icons::Icon::Speaker,
         "audio sfx"},
    Tool{"Quick Chat", "Set up custom quick chat messages.", ToolCategory::Utility, icons::Icon::Chat},
    Tool{"Wheel Camber", "Adjust how your wheels are angled.", ToolCategory::Visuals, icons::Icon::Wheel},
    Tool{"Instant Suite", "Choose what happens after a match.", ToolCategory::Gameplay, icons::Icon::Clock,
         "auto queue requeue automatically queue again enter freeplay return to main menu"},
    Tool{"Custom Cars", "Manage custom car models.", ToolCategory::Visuals, icons::Icon::Car},
    Tool{"Wheel Trim", "Customize wheel trim colors.", ToolCategory::Visuals, icons::Icon::Rim},
    Tool{"Headlights", "Customize your local headlight color.", ToolCategory::Visuals, icons::Icon::Headlight},
    Tool{"Match Map", "Always play matches on your chosen arena.", ToolCategory::Gameplay, icons::Icon::Workshop},
    Tool{"Reset Indicator", "Customize the color of your flip reset indicator.", ToolCategory::Gameplay, icons::Icon::Refresh},
    Tool{"Demo Smoke", "Hide demolition smoke clouds for clearer visibility.", ToolCategory::Gameplay, icons::Icon::EyeOff},
    Tool{"Invite by ID", "Send a live in-game party invite to anyone by their Epic ID.", ToolCategory::Utility, icons::Icon::Link,
         "epic invite party"},
    Tool{"Auto GG", "Automatically send 'gg' in chat when a match ends.", ToolCategory::Gameplay, icons::Icon::Trophy},
    Tool{"Car Trim", "Customize your car trim/outline color or enable rainbow mode.", ToolCategory::Visuals, icons::Icon::CarSide},
    Tool{"Boost Colors", "Customize your boost color or enable rainbow mode.", ToolCategory::Visuals, icons::Icon::Flame},
    Tool{"Map Merge", "Play one arena's field inside another arena's surroundings.", ToolCategory::Gameplay, icons::Icon::Layers},
    Tool{"Aerial Trainer", "Match approaching ghost cars mid-air in Freeplay.", ToolCategory::Gameplay, icons::Icon::ArrowUpRight,
         "ghost cars training"},
    Tool{"Fake Credits", "Experimental: toggle client-side Credits and Tournament Credits for Item Shop and Tournament Cups.", ToolCategory::Utility, icons::Icon::Star},
    Tool{"Fake Drops", "Spawn and remove client-side Drops that can be opened in-game.", ToolCategory::Utility, icons::Icon::Gift},
    Tool{"Unlimited Flips", "Flip as often as you want in Freeplay, with no cooldown.", ToolCategory::Gameplay,
         icons::Icon::Infinity, "dodge double jump flip reset no cooldown training"},
    Tool{"Spotify Overlay", "Show the song you are listening to while you play.", ToolCategory::Utility,
         icons::Icon::Music, "music now playing song artist album"},
};
// Display order inside each category (index 5 / Underglow removed).
inline constexpr std::array order{
    0, 1, 20, 21, 3, 10, 12, 13, 14, 16,
    2, 4, 27, 6, 15, 22, 23, 26, 17, 18, 19, 7, 8, 9, 11, 24, 25
};
}  // namespace rs::ui::plugins
