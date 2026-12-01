#pragma once

#include "StartupIdentityHandshake.h"
#include "StartupMediaFoundationPlayer.h"

namespace renegade::studio
{
    // Media Foundation and the first-run prompt can own child keyboard focus.
    // Route startup keys before dispatch so the intended stage owns them even
    // when a queued message names one of those child windows.
    [[nodiscard]] inline bool RouteStartupMediaInput(
        const MSG& message, StartupMediaFoundationPlayer& player)
    {
        if (message.message != WM_KEYDOWN)
            return false;
        if (StartupMediaFoundationPlayer::IsSkipKey(message.wParam, message.lParam))
            (void)player.RequestSkip();
        return true;
    }

    [[nodiscard]] inline bool RouteStartupHandshakeInput(
        const MSG& message, StartupIdentityHandshake& handshake)
    {
        if (message.message != WM_KEYDOWN)
            return false;
        if (message.wParam == VK_RETURN && !(message.lParam & (1LL << 30)))
            (void)handshake.ActivateByKeyboard();
        return true;
    }

    inline void RestoreStartupKeyboardFocus(HWND parent) noexcept
    {
        if (!IsWindow(parent) || IsIconic(parent))
            return;
        const HWND foreground = GetForegroundWindow();
        // Returning from a child prompt must not activate Studio over another
        // application if the user switched away during playback.
        if (foreground && GetAncestor(foreground, GA_ROOTOWNER) == parent)
            SetFocus(parent);
    }

    [[nodiscard]] inline bool StartupWindowIsAlive(
        const MSG& message, HWND parent) noexcept
    {
        return message.message != WM_QUIT && IsWindow(parent);
    }
}
