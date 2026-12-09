// The application owns buff lifetime from startup to shutdown.
#include "stdafx.h"
#include "App/LegacyBuffAccess.h"

#ifdef CSK_DEBUG_RENDER_BOUNDINGBOX
bool g_bRenderBoundingBox = false;
#endif  // CSK_DEBUG_RENDER_BOUNDINGBOX

BuffStateSystemPtr g_BuffSystem;

BuffStateSystem& TheBuffStateSystem()
{
    assert(g_BuffSystem);
    return *g_BuffSystem;
}

BuffScriptLoader& TheBuffInfo()
{
    return TheBuffStateSystem().GetBuffInfo();
}

BuffTimeControl& TheBuffTimeControl()
{
    return TheBuffStateSystem().GetBuffTimeControl();
}

BuffStateValueControl& TheBuffStateValueControl()
{
    return TheBuffStateSystem().GetBuffStateValueControl();
}
