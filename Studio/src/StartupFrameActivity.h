#pragma once

namespace renegade::studio::startup
{
    // A covered startup frame must exist before its cover opens, even if
    // Windows declines foreground activation. Restore the ordinary activity
    // policy immediately, including when frame submission throws.
    template<typename RenderFrame>
    void RunCoveredFrame(bool& alwaysActive, RenderFrame&& renderFrame)
    {
        struct RestoreActivity final
        {
            bool& flag;
            bool previous;
            ~RestoreActivity() { flag = previous; }
        } restore{alwaysActive, alwaysActive};
        alwaysActive = true;
        renderFrame();
    }
}
