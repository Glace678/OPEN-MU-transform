// 职责：为地图物件、怪物及装备模型预解码多材质贴图。
// 不变量：新索引只在轮到原网格时领取；失败也按原方式消耗该索引，复用不占新号。
#include "stdafx.h"
#include "Render/Sprites/GlobalBitmap.h"
#include "Render/Sprites/OrderedTextureDecode.h"
#include "Render/Sprites/TextureBatchCost.h"
#include <unordered_set>

GLuint CGlobalBitmap::AdoptModelImage(const ModelBitmapRequest& r, BitmapPtr pixels, bool prepared)
{
    if (!r.read)
        return BITMAP_UNKNOWN;
    if (!prepared)
        return LoadImage(r.filename, r.filter, r.wrap);
    if (auto* found = FindTexture(r.filename))
    {
        if (!found->Ref || _wcsicmp(found->FileName, r.filename.c_str()))
            return BITMAP_UNKNOWN;
        ++found->Ref;
        return found->BitmapIndex;
    }

    const auto id = GenerateTextureIndex();
    if (id == BITMAP_UNKNOWN)
        return BITMAP_UNKNOWN;
    const BitmapLoadRequest named{id, r.filename, r.filter, r.wrap};
    if (PrepareSlot(named) != SlotState::Reused)
    {
        if (pixels)
            pixels->BitmapIndex = id;
        if (!UploadPrepared(named, std::move(pixels)))
            return BITMAP_UNKNOWN;
    }
    m_setNonamedIndex.insert(id);
    return id;
}

void CGlobalBitmap::LoadModelImages(std::span<const ModelBitmapRequest> requests, const ModelBitmapReady& ready,
                                    unsigned workers)
{
    const auto scalar = [&] {
        for (std::size_t i = 0; i < requests.size(); ++i)
            ready(i, AdoptModelImage(requests[i], nullptr, false));
    };
    if (requests.size() < 2 || workers == 1)
        return scalar();

    std::vector<bool> cold(requests.size());
    std::unordered_set<std::wstring> firstUse;
    firstUse.reserve(requests.size());
    std::size_t coldCount = 0;
    for (std::size_t i = 0; i < requests.size(); ++i)
    {
        const auto& r = requests[i];
        cold[i] = r.read && firstUse.insert(FoldFilename(r.filename)).second && !FindTexture(r.filename);
        coldCount += cold[i];
    }
    const auto needsPixels = [&](std::size_t i) { return cold[i]; };
    if (!Render::Sprites::WorthParallelDecode(requests, needsPixels, coldCount, workers))
        return scalar();

    // A provisional dynamic ID selects the ordinary model decoder, never font/mutable handling.
    // Recheck the registry when publishing: an earlier slot may have loaded the same filename.
    const auto decode = [&](std::size_t i) -> BitmapPtr {
        const auto& r = requests[i];
        if (!cold[i])
            return {};
        return PrepareBitmap({BITMAP_NONAMED_TEXTURES_BEGIN, r.filename, r.filter, r.wrap}, true);
    };
    const auto publish = [&](std::size_t i, BitmapPtr pixels) {
        ready(i, AdoptModelImage(requests[i], std::move(pixels), cold[i]));
        return true;
    };
    Render::Sprites::DecodeInOrder<BitmapPtr>(requests.size(), workers, decode, publish);
}
