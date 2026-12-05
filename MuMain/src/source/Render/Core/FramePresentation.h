#pragma once

namespace Render::Presentation
{
// An interstitial (loading bar / legacy dialog) may also swap. It must not
// consume a screenshot latched for a complete login, character or world frame.
template <class Flush, class Capture, class Present>
void Submit(bool completeScene, Flush flush, Capture capture, Present present)
{
    flush();
    if (completeScene)
        capture();
    present();
}
}
