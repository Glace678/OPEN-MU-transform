// Purpose: load terrain height and lighting images.
// Entry points: CreateTerrain, OpenTerrainHeight and OpenTerrainLight.
// Collaborators: the world data writer and CPU normal helpers.
// Invariant: height image decoding and map scaling retain the original behavior.
#include "stdafx.h"
#include "ZzzLodTerrain.h"
#include "TerrainPipelineParts.h"
#include "TerrainLighting.h"
#include "TerrainVisibilityRuntime.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Render/Textures/ZzzTexture.h"
#include "World/MapInfra/MapManager.h"
#include "Data/World/TerrainData.h"
#include "I18N/All.h"
#include <algorithm>
#include <array>
#include <cstring>
#include <iterator>

void OpenTerrainLight(wchar_t* FileName)
{
    const bool loaded = OpenJpegBuffer(FileName, &TerrainLight[0][0]);
    if (!loaded)
    {
        g_ErrorReport.Write(L"Could not load terrain light '%ls'; initializing it to black.\r\n", FileName);
        memset(TerrainLight, 0, sizeof(TerrainLight));
    }

    // Clamp channels to [0, 1]
    for (int i = 0; i < TERRAIN_SIZE * TERRAIN_SIZE; i++)
    {
        for (int j = 0; j < 3; j++)
        {
            if (TerrainLight[i][j] < 0.f)
                TerrainLight[i][j] = 0.f;
            else if (TerrainLight[i][j] > 1.f)
                TerrainLight[i][j] = 1.f;
        }
    }

    CreateTerrainNormal();
    CreateTerrainLight();

    /*
    #ifdef BATTLE_CASTLE
            if (battleCastle::InBattleCastle())
            g_fFrustumRange = -80.f;
        else
        #endif
            g_fFrustumRange = -40.f;
    */
}

void SaveTerrainLight(wchar_t* FileName)
{
    auto* Buffer = new unsigned char[TERRAIN_SIZE * TERRAIN_SIZE * 3];
    for (int i = 0; i < TERRAIN_SIZE * TERRAIN_SIZE; ++i)
    {
        for (int j = 0; j < 3; ++j)
        {
            float Light       = TerrainLight[i][j] * 255.f;
            Light = std::clamp(Light, 0.f, 255.f);
            Buffer[i * 3 + j] = static_cast<unsigned char>(Light);
        }
    }
    WriteJpeg(FileName, TERRAIN_SIZE, TERRAIN_SIZE, Buffer, 100);
    delete[] Buffer;
}

void CreateTerrain(wchar_t* FileName, bool bNew)
{
    ActiveTerrain = true;
    if (bNew)
    {
        OpenTerrainHeightNew(FileName);
    }
    else
    {
        OpenTerrainHeight(FileName);
    }

    CreateSun();
}

unsigned char BMPHeader[1080];

bool IsTerrainHeightExtMap(int iWorld)
{
    return (iWorld == WD_42CHANGEUP3RD_2ND || gMapManager.IsPKField() || iWorld == WD_66DOPPLEGANGER2);
}

namespace
{
constexpr int kPalettedHeaderBytes = 1080;

void BuildHeightFilePath(const wchar_t* filename, wchar_t (&path)[256])
{
    wchar_t stem[256]{};
    const auto maxCopy = std::size(stem) - 1;
    for (std::size_t i = 0; i < maxCopy && filename[i] != L'\0'; ++i)
    {
        stem[i] = filename[i];
        stem[i + 1] = L'\0';
        if (filename[i] == L'.')
            break;
    }
    _snwprintf(path, std::size(path) - 1, L"Data\\%lsOZB", stem);
}

void ReportTerrainHeightFailure(wchar_t* Text)
{
    g_ErrorReport.Write(Text);
    g_ErrorReport.Write(L"\r\n");
    MessageBox(g_hWnd, Text, NULL, MB_OK);
    SendMessage(g_hWnd, WM_DESTROY, 0, 0);
}

void DecodePalettedTerrainHeight(const unsigned char* Buffer)
{
    memcpy(BMPHeader, Buffer, kPalettedHeaderBytes);

    for (int i = 0; i < 256; i++)
    {
        const unsigned char* src    = &Buffer[kPalettedHeaderBytes + i * 256];
        float*               dst    = &BackTerrainHeight[i * 256];
        const float          factor = (gMapManager.WorldActive == WD_55LOGINSCENE) ? 3.0f : 1.5f;
        for (int j = 0; j < 256; j++)
        {
            *dst = (float)(*src) * factor;
            src++;
            dst++;
        }
    }

}
} // namespace

bool OpenTerrainHeight(wchar_t* filename)
{
    if (!filename)
        return false;

    constexpr int Size = TERRAIN_SIZE * TERRAIN_SIZE + kPalettedHeaderBytes;
    wchar_t FileName[256]{};
    BuildHeightFilePath(filename, FileName);
    FILE*   fp;
    errno_t err = _wfopen_s(&fp, FileName, L"rb");
    if (err != 0 || fp == NULL)
    {
        wchar_t Text[256];
        mu_swprintf_s(Text, std::size(Text), L"%ls file not found.", FileName);
        ReportTerrainHeightFailure(Text);
        return false;
    }

    if (fseek(fp, 0, SEEK_END) != 0)
    {
        fclose(fp);
        wchar_t Text[256];
        mu_swprintf_s(Text, std::size(Text), L"Failed to seek in %ls.", FileName);
        ReportTerrainHeightFailure(Text);
        return false;
    }

    long       fileSize     = ftell(fp);
    const long RequiredSize = Size + 4;
    if (fileSize < 0 || fileSize < RequiredSize)
    {
        fclose(fp);
        wchar_t Text[256];
        mu_swprintf_s(Text, std::size(Text), L"%ls is too small (%ld bytes, needs %ld).", FileName, fileSize,
                      RequiredSize);
        ReportTerrainHeightFailure(Text);
        return false;
    }

    if (fseek(fp, 4, SEEK_SET) != 0)
    {
        fclose(fp);
        wchar_t Text[256];
        mu_swprintf_s(Text, std::size(Text), L"Failed to rewind %ls.", FileName);
        ReportTerrainHeightFailure(Text);
        return false;
    }

    auto* Buffer = new unsigned char[Size];

    size_t readBytes = fread(Buffer, 1, Size, fp);
    fclose(fp);
    if (readBytes != Size)
    {
        delete[] Buffer;
        wchar_t Text[256];
        mu_swprintf_s(Text, std::size(Text), L"Failed to read %ls (expected %d bytes, got %zu).", FileName, Size,
                      readBytes);
        ReportTerrainHeightFailure(Text);
        return false;
    }

    DecodePalettedTerrainHeight(Buffer);
    delete[] Buffer;
    Render::Terrain::VisibilityRuntime::InvalidateAll();
    return true;
}

void SaveTerrainHeight(wchar_t* name)
{
    if (!name)
        return;

    auto* Buffer = new unsigned char[256 * 256];
    for (int i = 0; i < 256; i++)
    {
        float*         src    = &BackTerrainHeight[i * 256];
        unsigned char* dst    = &Buffer[(255 - i) * 256];
        const float    factor = (gMapManager.WorldActive == WD_55LOGINSCENE) ? 3.0f : 1.5f;
        for (int j = 0; j < 256; j++)
        {
            float Height = *src / factor;
            if (Height < 0.f)
                Height = 0.f;
            else if (Height > 255.f)
                Height = 255.f;
            *dst = (unsigned char)(Height);
            src++;
            dst++;
        }
    }
    FILE* fp = _wfopen(name, L"wb");
    if (!fp)
    {
        SafeDeleteArray(Buffer);
        return;
    }
    fwrite(BMPHeader, 1080, 1, fp);

    for (int i = 0; i < 256; i++)
        fwrite(Buffer + (255 - i) * 256, 256, 1, fp);

    SafeDeleteArray(Buffer);
    fclose(fp);
}

bool OpenTerrainHeightNew(const wchar_t* strFilename)
{
    if (!strFilename)
        return false;

    wchar_t FileName[256]{};
    BuildHeightFilePath(strFilename, FileName);
    FILE* fp = _wfopen(FileName, L"rb");
    if (!fp)
    {
        wchar_t Text[256];
        mu_swprintf_s(Text, std::size(Text), L"%ls file not found.", FileName);
        ReportTerrainHeightFailure(Text);
        return false;
    }

    if (fseek(fp, 0, SEEK_END) != 0)
    {
        fclose(fp);
        return false;
    }
    const long fileSize = ftell(fp);
    const long requiredBytes =
        static_cast<long>(4 + sizeof(BITMAPFILEHEADER) + sizeof(BITMAPINFOHEADER) + TERRAIN_SIZE * TERRAIN_SIZE * 3);
    if (fileSize < requiredBytes || fseek(fp, 0, SEEK_SET) != 0)
    {
        fclose(fp);
        wchar_t Text[256];
        mu_swprintf_s(Text, std::size(Text), L"%ls is too small (%ld bytes, needs %ld).", FileName, fileSize,
                      requiredBytes);
        ReportTerrainHeightFailure(Text);
        return false;
    }

    const size_t dataSize  = static_cast<size_t>(fileSize);
    BYTE*        pbyData   = new BYTE[dataSize];
    const size_t readBytes = fread(pbyData, 1, dataSize, fp);
    fclose(fp);
    if (readBytes != dataSize)
    {
        delete[] pbyData;
        return false;
    }

    DWORD dwCurPos = 0;
    dwCurPos += 4;

    BITMAPINFOHEADER bmiHeader;
    BITMAPFILEHEADER header;

    memcpy(&header, &pbyData[dwCurPos], sizeof(BITMAPFILEHEADER));
    dwCurPos += sizeof(BITMAPFILEHEADER);

    memcpy(&bmiHeader, &pbyData[dwCurPos], sizeof(BITMAPINFOHEADER));
    dwCurPos += sizeof(BITMAPINFOHEADER);

    for (int i = 0; i < TERRAIN_SIZE * TERRAIN_SIZE; ++i)
    {
        BYTE* pbysrc = &pbyData[dwCurPos + i * 3];

        DWORD dwHeight  = 0;
        BYTE* pbyHeight = (BYTE*)&dwHeight;

        pbyHeight[0] = pbysrc[2];
        pbyHeight[1] = pbysrc[1];
        pbyHeight[2] = pbysrc[0];

        BackTerrainHeight[i] = (float)dwHeight;
        BackTerrainHeight[i] += g_fMinHeight;
    }

    delete[] pbyData;
    Render::Terrain::VisibilityRuntime::InvalidateAll();
    return true;
}

extern EGameScene SceneFlag;
