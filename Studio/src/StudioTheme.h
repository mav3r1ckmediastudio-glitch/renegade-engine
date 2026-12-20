#pragma once
#include <wiColor.h>

namespace renegade::studio::theme
{
// Studio's existing workspace palette and native font hierarchy. All editor
// surfaces are opaque; authored in-game presentation is a separate setting.
inline constexpr wi::Color Canvas{22, 22, 25, 255};
inline constexpr wi::Color Panel{35, 35, 40, 255};
inline constexpr wi::Color Idle{26, 26, 30, 255};
inline constexpr wi::Color Control{43, 43, 49, 255};
inline constexpr wi::Color Focus{57, 57, 65, 255};
inline constexpr wi::Color Active{133, 52, 16, 255};
inline constexpr wi::Color Text{244, 244, 244, 255};
inline constexpr wi::Color Muted{178, 178, 176, 255};
inline constexpr wi::Color Border{65, 65, 73, 255};
inline constexpr wi::Color Selected{65, 43, 32, 255};
inline constexpr wi::Color Accent{234, 116, 49, 255};
inline constexpr wi::Color AccentHover{255, 157, 87, 255};
inline constexpr wi::Color Disabled{41, 45, 48, 255};
inline constexpr wi::Color DisabledText{129, 138, 144, 255};
inline constexpr int HeadingSize = 16;
inline constexpr int ControlSize = 14;
inline constexpr int ScriptSize = 18;
inline constexpr int CaptionSize = 13;
} // namespace renegade::studio::theme
