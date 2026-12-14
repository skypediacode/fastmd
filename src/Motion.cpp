#include "Motion.h"

#include <windows.h>

namespace {
std::optional<bool> g_override;
}

bool Motion::enabled()
{
    if (g_override)
        return *g_override;
    BOOL animations = TRUE;
    if (!SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animations, 0))
        return true;
    return animations != FALSE;
}

void Motion::setEnabledForTesting(std::optional<bool> enabled)
{
    g_override = enabled;
}
