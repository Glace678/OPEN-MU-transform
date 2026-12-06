// 职责：读取模型及按原网格次序绑定贴图。
// 契约：隐藏、缺失纹理回退、皮肤/头发标记和弹窗只在 GL 所属线程处理。
//////////////////////////////////////////////////////////////////////

#include "stdafx.h"
#include "LoadData.h"

#include <codecvt>
#include <cstring>
#include <locale>
#include <string>
#include <string_view>
#ifdef _WIN32
#include <shlwapi.h>
#endif

#include "Render/Sprites/GlobalBitmap.h"

#include "Render/Models/ZzzBMD.h"
#include "Render/Textures/ZzzTexture.h"

CLoadData gLoadData;

CLoadData::CLoadData()  // OK
{}

CLoadData::~CLoadData()  // OK
{}

void CLoadData::AccessModel(int Type, const wchar_t* Dir, const wchar_t* FileName, int i)
{
    if (!Models || Type < 0 || Type >= MAX_MODELS || !Dir || !FileName)
    {
        return;
    }

    wchar_t Name[128] = {};
    if (i == -1)
        swprintf(Name, sizeof(Name) / sizeof(Name[0]), L"%ls.bmd", FileName);
    else if (i < 10)
        swprintf(Name, sizeof(Name) / sizeof(Name[0]), L"%ls0%d.bmd", FileName, i);
    else
        swprintf(Name, sizeof(Name) / sizeof(Name[0]), L"%ls%d.bmd", FileName, i);
    Name[(sizeof(Name) / sizeof(Name[0])) - 1] = L'\0';

    bool Success = false;

    Models[Type].m_iBMDSeqID = Type;

    Success = Models[Type].Open2(Dir, Name);

    if (Success == false && (wcscmp(FileName, L"Monster") == 0 || wcscmp(FileName, L"Player") == 0 ||
                             wcscmp(FileName, L"PlayerTest") == 0 || wcscmp(FileName, L"Angel") == 0))
    {
        wchar_t Text[256] = {};
        swprintf(Text, sizeof(Text) / sizeof(Text[0]), L"%ls file does not exist.", Name);
        Text[(sizeof(Text) / sizeof(Text[0])) - 1] = L'\0';
        MessageBox(g_hWnd, Text, NULL, MB_OK);
        SendMessage(g_hWnd, WM_DESTROY, 0, 0);
    }
}

namespace
{
struct ModelMaterial
{
    std::wstring basename;
    bool hidden{}, skin{}, hair{};
};

std::wstring MeshFileName(std::string_view name)
{
    if (name.empty())
        return {};
    const int bytes = static_cast<int>(name.size());
    const int chars = MultiByteToWideChar(CP_UTF8, 0, name.data(), bytes, nullptr, 0);
    if (chars <= 0)
        return {};
    std::wstring result(static_cast<std::size_t>(chars), wchar_t{});
    if (MultiByteToWideChar(CP_UTF8, 0, name.data(), bytes, result.data(), chars) <= 0)
        return {};
    return result;
}

ModelMaterial DescribeMaterial(const Texture_t& texture, const wchar_t* folder, int wrap, int filter,
                               ModelBitmapRequest& request)
{
    const std::string_view raw(texture.FileName, strnlen(texture.FileName, sizeof(texture.FileName)));
    ModelMaterial material{MeshFileName(raw)};
    request.read = false;
    if (material.basename.empty())
        return material;

    material.hidden = raw.starts_with("hid");
    material.skin = raw.starts_with("ski") || !wcsnicmp(material.basename.c_str(), L"level", 5);
    material.hair = raw.starts_with("hair");
    request.filename = L"Data\\";
    if (folder)
        request.filename += folder;
    request.filename += material.basename;
    wchar_t ext[_MAX_EXT]{};
    _wsplitpath(material.basename.c_str(), nullptr, nullptr, nullptr, ext);
    const auto initial = tolower(ext[1]);
    request.read = !material.hidden && (initial == 't' || initial == 'j');
    request.filter = initial == 't' ? static_cast<GLuint>(GL_NEAREST) : static_cast<GLuint>(filter);
    request.wrap = static_cast<GLuint>(wrap);
    return material;
}

void ReportMissingModelImage(const BMD& model, const std::wstring& fullPath)
{
    wchar_t message[256]{};
    swprintf(message, std::size(message), L"OpenTexture Failed: %ls of %.32hs", fullPath.c_str(), model.Name);
    message[std::size(message) - 1] = wchar_t{};
#ifdef FOR_WORK
    PopUpErrorCheckMsgBox(message);
#else
    PopUpErrorCheckMsgBox(message, true);
#endif
}

void BindMaterial(BMD& model, std::size_t mesh, const ModelMaterial& material,
                  const ModelBitmapRequest& request, GLuint resolved)
{
    auto& index = model.IndexTexture[mesh];
    index = material.hidden ? static_cast<GLuint>(BITMAP_HIDE) : resolved;
    if (material.basename.empty())
        return;
    if (material.skin || material.hair)
    {
        auto* bitmap = index != BITMAP_UNKNOWN ? Bitmaps.FindTexture(index)
                                               : Bitmaps.FindTextureByName(material.basename);
        if (bitmap)
        {
            bitmap->IsSkin = material.skin;
            bitmap->IsHair = material.hair;
        }
    }
    if (index != BITMAP_UNKNOWN)
        return;
    if (auto* fallback = Bitmaps.FindTextureByName(material.basename))
    {
        Bitmaps.LoadImage(fallback->BitmapIndex, fallback->FileName);
        index = fallback->BitmapIndex;
        return;
    }
    ReportMissingModelImage(model, request.filename);
}
}

void CLoadData::OpenTexture(int Model, const wchar_t* SubFolder, int Wrap, int Type, bool Check)
{
    (void)Check;
    if (!Models || Model < 0 || Model >= MAX_MODELS)
        return;
    auto& model = Models[Model];
    if (model.NumMeshs <= 0 || !model.Textures || !model.IndexTexture)
        return;
    if (model.NumMeshs == 1)
    {
        ModelBitmapRequest request;
        const auto material = DescribeMaterial(model.Textures[0], SubFolder, Wrap, Type, request);
        const auto id = request.read ? Bitmaps.LoadImage(request.filename, request.filter, request.wrap)
                                     : static_cast<GLuint>(BITMAP_UNKNOWN);
        BindMaterial(model, 0, material, request, id);
        return;
    }

    std::vector<ModelBitmapRequest> requests(model.NumMeshs);
    std::vector<ModelMaterial> materials;
    materials.reserve(requests.size());
    for (std::size_t i = 0; i < requests.size(); ++i)
        materials.push_back(DescribeMaterial(model.Textures[i], SubFolder, Wrap, Type, requests[i]));
    Bitmaps.LoadModelImages(requests, [&](std::size_t i, GLuint id) {
        BindMaterial(model, i, materials[i], requests[i], id);
    });
}
