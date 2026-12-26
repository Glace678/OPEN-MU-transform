// Responsibility: Regression tests for CSlider art-unit geometry and guarded drag division across DPI scales.
// Entry: Registered as slider_geometry_tests via MuMain/tests/ui/CMakeLists.txt.
// Invariants: m_Size and m_nThumbRange stay in art units; zero-range drags never divide by zero.
#include "stdafx.h"
#include "doctest.h"
#include "Core/Input/Input.h"
#include "UI/Widgets/Slider.h"

#include <array>

namespace
{
struct ResolutionScope
{
    ResolutionScope(float scaleX, float scaleY)
    {
        g_fScreenRate_x = scaleX;
        g_fScreenRate_y = scaleY;
        CInput::Instance().Reset();
    }

    ~ResolutionScope()
    {
        g_fScreenRate_x = 1.0f;
        g_fScreenRate_y = 1.0f;
        CInput::Instance().Reset();
    }
};

struct ViewportCase
{
    int widthPx;
    int heightPx;
};

class InspectableSlider : public CSlider
{
public:
    int  ThumbRangeArt() const { return m_nThumbRange; }
    SIZE SizeArt() const { return m_Size; }
    void ForceSlideRangeForTest(int range) { m_nSlideRange = range; }
};

constexpr int   TrackWidthArt      = 100;
constexpr int   TrackHeightArt     = 16;
constexpr int   ThumbWidthArt      = 18;
constexpr int   ThumbHeightArt     = 16;
constexpr int   ExpectedTravelArt  = TrackWidthArt - ThumbWidthArt;
constexpr int   SlideRangeSteps    = 10;
constexpr float SliderOriginXArt   = 40.0f;
constexpr float SliderOriginYArt   = 60.0f;

SImgInfo MakeImgInfo(int widthArt, int heightArt)
{
    SImgInfo info = {};
    info.nTexID   = -1;
    info.nWidth   = widthArt;
    info.nHeight  = heightArt;
    return info;
}

void BeginDragAtThumbCenter(CSlider& slider, float originXArt, float originYArt, float thumbWArt, float thumbHArt)
{
    const LONG startX = static_cast<LONG>((originXArt + thumbWArt * 0.5f) * CSprite::ResolutionScaleX());
    const LONG startY = static_cast<LONG>((originYArt + thumbHArt * 0.5f) * CSprite::ResolutionScaleY());
    auto&      input  = CInput::Instance();
    input.SetCursorDevice(startX, startY);
    input.SetLBtnUp(false);
    input.SetLBtnHeldDn(true);
    slider.Update(16.0);
}
}  // namespace

TEST_CASE("CSlider keeps exact 82 art-px travel and 1x device height across resolutions and DPI scales")
{
    constexpr std::array<ViewportCase, 5> viewports = {{
        {800, 600},
        {1920, 1080},
        {2560, 1440},
        {3440, 1440},
        {3840, 2160},
    }};
    constexpr std::array<float, 3> dpiScales = {1.0f, 1.5f, 2.0f};

    for (const auto& viewport : viewports)
    {
        for (float dpiScale : dpiScales)
        {
            const float     scaleX = (static_cast<float>(viewport.widthPx) / 640.0f) * dpiScale;
            const float     scaleY = (static_cast<float>(viewport.heightPx) / 480.0f) * dpiScale;
            ResolutionScope scope(scaleX, scaleY);
            CAPTURE(viewport.widthPx);
            CAPTURE(viewport.heightPx);
            CAPTURE(dpiScale);

            SImgInfo          thumb = MakeImgInfo(ThumbWidthArt, ThumbHeightArt);
            SImgInfo          back  = MakeImgInfo(TrackWidthArt, TrackHeightArt);
            InspectableSlider slider;
            slider.Create(&thumb, &back, nullptr, nullptr, false);
            slider.SetPositionArt(SliderOriginXArt, SliderOriginYArt);
            slider.SetSlideRange(SlideRangeSteps);
            slider.Show(true);
            slider.SetEnable(true);

            CHECK(slider.ThumbRangeArt() == ExpectedTravelArt);
            CHECK(slider.SizeArt().cx == TrackWidthArt);
            CHECK(slider.SizeArt().cy == ThumbHeightArt);
            CHECK(slider.GetWidth() == static_cast<int>(TrackWidthArt * scaleX));
            CHECK(slider.GetHeight() == static_cast<int>(ThumbHeightArt * scaleY));

            BeginDragAtThumbCenter(slider, SliderOriginXArt, SliderOriginYArt, static_cast<float>(ThumbWidthArt),
                                   static_cast<float>(ThumbHeightArt));
            CHECK((slider.GetState() & SLD_STATE_THUMB_DRG) != 0);

            const LONG endX = static_cast<LONG>((SliderOriginXArt + TrackWidthArt) * scaleX);
            const LONG midY = static_cast<LONG>((SliderOriginYArt + ThumbHeightArt * 0.5f) * scaleY);
            CInput::Instance().SetCursorDevice(endX, midY);
            slider.Update(16.0);
            CHECK(slider.GetSlidePos() == SlideRangeSteps);

            const LONG startX = static_cast<LONG>(SliderOriginXArt * scaleX);
            CInput::Instance().SetCursorDevice(startX, midY);
            slider.Update(16.0);
            CHECK(slider.GetSlidePos() == 0);
        }
    }
}

TEST_CASE("CSlider preserves 640x480 1.0x baseline geometry and vertical art-unit metrics")
{
    {
        ResolutionScope   scope(1.0f, 1.0f);
        SImgInfo          thumb = MakeImgInfo(ThumbWidthArt, ThumbHeightArt);
        SImgInfo          back  = MakeImgInfo(TrackWidthArt, TrackHeightArt);
        InspectableSlider slider;
        slider.Create(&thumb, &back, nullptr, nullptr, false);
        CHECK(slider.ThumbRangeArt() == ExpectedTravelArt);
        CHECK(slider.GetWidth() == TrackWidthArt);
        CHECK(slider.GetHeight() == ThumbHeightArt);
    }

    for (float dpiScale : std::array<float, 3>{1.0f, 1.5f, 2.0f})
    {
        const float     scaleX = 6.0f * dpiScale;
        const float     scaleY = 4.5f * dpiScale;
        ResolutionScope scope(scaleX, scaleY);

        SImgInfo          thumb = MakeImgInfo(ThumbHeightArt, ThumbWidthArt);
        SImgInfo          back  = MakeImgInfo(ThumbHeightArt, TrackWidthArt);
        InspectableSlider slider;
        slider.Create(&thumb, &back, nullptr, nullptr, true);
        slider.SetPositionArt(SliderOriginXArt, SliderOriginYArt);
        slider.SetSlideRange(SlideRangeSteps);
        slider.Show(true);
        slider.SetEnable(true);

        CHECK(slider.ThumbRangeArt() == ExpectedTravelArt);
        CHECK(slider.SizeArt().cx == ThumbHeightArt);
        CHECK(slider.SizeArt().cy == TrackWidthArt);
        CHECK(slider.GetWidth() == static_cast<int>(ThumbHeightArt * scaleX));
        CHECK(slider.GetHeight() == static_cast<int>(TrackWidthArt * scaleY));

        BeginDragAtThumbCenter(slider, SliderOriginXArt, SliderOriginYArt, static_cast<float>(ThumbHeightArt),
                               static_cast<float>(ThumbWidthArt));
        const LONG midX = static_cast<LONG>((SliderOriginXArt + ThumbHeightArt * 0.5f) * scaleX);
        const LONG endY = static_cast<LONG>((SliderOriginYArt + TrackWidthArt) * scaleY);
        CInput::Instance().SetCursorDevice(midX, endY);
        slider.Update(16.0);
        CHECK(slider.GetSlidePos() == SlideRangeSteps);
    }
}

TEST_CASE("CSlider clamps zero or negative thumb travel and skips drag division safely")
{
    constexpr std::array<bool, 2> orientations = {false, true};
    constexpr std::array<int, 2>  trackSizes   = {ThumbWidthArt, ThumbWidthArt - 4};

    for (bool isVertical : orientations)
    {
        for (int trackExtent : trackSizes)
        {
            ResolutionScope scope(6.0f, 4.5f);
            SImgInfo        thumb = MakeImgInfo(ThumbWidthArt, ThumbWidthArt);
            SImgInfo        back  = MakeImgInfo(trackExtent, trackExtent);

            InspectableSlider slider;
            slider.Create(&thumb, &back, nullptr, nullptr, isVertical);
            slider.SetPositionArt(SliderOriginXArt, SliderOriginYArt);
            slider.SetSlideRange(SlideRangeSteps);
            slider.SetSlidePos(4);
            slider.Show(true);
            slider.SetEnable(true);

            CHECK(slider.ThumbRangeArt() == 0);

            BeginDragAtThumbCenter(slider, SliderOriginXArt, SliderOriginYArt, static_cast<float>(ThumbWidthArt),
                                   static_cast<float>(ThumbWidthArt));
            CHECK((slider.GetState() & SLD_STATE_THUMB_DRG) != 0);

            const LONG movedX = static_cast<LONG>((SliderOriginXArt + 50.0f) * CSprite::ResolutionScaleX());
            const LONG movedY = static_cast<LONG>((SliderOriginYArt + 50.0f) * CSprite::ResolutionScaleY());
            CInput::Instance().SetCursorDevice(movedX, movedY);
            slider.Update(16.0);
            CHECK(slider.GetSlidePos() == 4);
        }
    }

    // Defensive check: zero m_nSlideRange must also skip division without UB.
    ResolutionScope   scope(3.0f, 2.25f);
    SImgInfo          thumb = MakeImgInfo(ThumbWidthArt, ThumbHeightArt);
    SImgInfo          back  = MakeImgInfo(TrackWidthArt, TrackHeightArt);
    InspectableSlider slider;
    slider.Create(&thumb, &back, nullptr, nullptr, false);
    slider.SetPositionArt(SliderOriginXArt, SliderOriginYArt);
    slider.SetSlidePos(0);
    slider.ForceSlideRangeForTest(0);
    slider.Show(true);
    slider.SetEnable(true);
    BeginDragAtThumbCenter(slider, SliderOriginXArt, SliderOriginYArt, static_cast<float>(ThumbWidthArt),
                           static_cast<float>(ThumbHeightArt));
    const LONG movedX = static_cast<LONG>((SliderOriginXArt + 60.0f) * CSprite::ResolutionScaleX());
    const LONG midY   = static_cast<LONG>((SliderOriginYArt + ThumbHeightArt * 0.5f) * CSprite::ResolutionScaleY());
    CInput::Instance().SetCursorDevice(movedX, midY);
    slider.Update(16.0);
    CHECK(slider.GetSlidePos() == 0);
}
