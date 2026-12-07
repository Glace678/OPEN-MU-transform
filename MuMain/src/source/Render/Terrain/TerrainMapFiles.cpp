// Purpose: read and write terrain attributes and layer mapping files.
// Entry points: OpenTerrainMapping and OpenTerrainAttribute.
// Collaborators: TerrainData, map decoding and live world storage.
// Invariant: map IDs and data validation follow the original format.
#include "stdafx.h"
#include "ZzzLodTerrain.h"
#include "TerrainPipelineParts.h"
#include "TerrainVisibilityRuntime.h"
#include "Core/IO/BinaryFile.h"
#include "Data/World/TerrainData.h"
#include "Engine/Object/ZzzInfomation.h"
#include "Engine/Object/ZzzOpenData.h"
#include "GameLogic/Events/CSChaosCastle.h"
#include "World/MapInfra/w_MapHeaders.h"
#include "I18N/All.h"
#include <array>
#include <cmath>
#include <cstring>

void InitTerrainMappingLayer()
{
    for (int i = 0; i < TERRAIN_SIZE * TERRAIN_SIZE; ++i)
    {
        TerrainMappingLayer1[i] = 0;
        TerrainMappingLayer2[i] = 255;
        TerrainMappingAlpha[i]  = 0.0f;
        TerrainGrassTexture[i]  = static_cast<float>(rand() % 4) / 4.0f;
    }
}

void ExitProgram()
{
    MessageBoxW(g_hWnd, I18N::Game::DataError, NULL, MB_OK);
    PostQuitMessage(0);
}

namespace
{
std::optional<std::vector<std::uint8_t>> ReadEncryptedTerrainFile(const wchar_t* path)
{
    // Fixed 256x256 files use at most 192 KiB; leave room for padding.
    constexpr std::size_t MaximumTerrainFileSize = 1024 * 1024;
    auto                  encrypted              = Core::IO::ReadBinaryFile(path, MaximumTerrainFileSize);
    if (!encrypted || encrypted->empty())
        return std::nullopt;
    std::vector<std::uint8_t> decoded(encrypted->size());
    MapFileDecrypt(decoded.data(), encrypted->data(), static_cast<int>(encrypted->size()));
    return decoded;
}
}

int OpenTerrainAttribute(wchar_t* FileName)
{
    auto bytes = ReadEncryptedTerrainFile(FileName);
    if (!bytes)
    {
        wchar_t text[256];
        mu_swprintf(text, L"%ls could not be read.", FileName);
        g_ErrorReport.Write(text);
        g_ErrorReport.Write(L"\r\n");
        MessageBox(g_hWnd, text, NULL, MB_OK);
        SendMessage(g_hWnd, WM_DESTROY, 0, 0);
        return -1;
    }

    BuxConvert(bytes->data(), static_cast<int>(bytes->size()));
    const int iMap = Data::Terrain::ParseAttributes(*bytes, TerrainWall);
    Render::Terrain::VisibilityRuntime::InvalidateAll();
    if (iMap < 0)
        return -1;

    bool Error = false;
    // Check active world
    switch (gMapManager.WorldActive)
    {
        case WD_0LORENCIA:
            if (TerrainWall[123 * TERRAIN_SIZE + 135] != 5)
                Error = true;
            break;
        case WD_1DUNGEON:
            if (TerrainWall[120 * TERRAIN_SIZE + 227] != 4)
                Error = true;
            break;
        case WD_2DEVIAS:
            if (TerrainWall[55 * TERRAIN_SIZE + 208] != 5)
                Error = true;
            break;
        case WD_3NORIA:
            if (TerrainWall[119 * TERRAIN_SIZE + 186] != 5)
                Error = true;
            break;
        case WD_4LOSTTOWER:
            if (TerrainWall[75 * TERRAIN_SIZE + 193] != 5)
                Error = true;
            break;
    }

    for (int i = 0; i < TERRAIN_SIZE * TERRAIN_SIZE; i++)
    {
        TerrainWall[i] = TerrainWall[i] & 0xFF;
        if (TerrainWall[i] >= 128)
            Error = true;
    }

    if (Error)
    {
        ExitProgram();
        return (-1);
    }

    return iMap;
}

bool SaveTerrainAttribute(wchar_t* FileName, int iMap)
{
    FILE* fp = _wfopen(FileName, L"wb");
    if (fp == NULL)
    {
        wchar_t Text[256];
        mu_swprintf_s(Text, std::size(Text), L"%ls file not found.", FileName);
        g_ErrorReport.Write(Text);
        g_ErrorReport.Write(L"\r\n");
        MessageBox(g_hWnd, Text, NULL, MB_OK);
        SendMessage(g_hWnd, WM_DESTROY, 0, 0);
        return false;
    }
    // Write the same layout, width and encoding which OpenTerrainAttribute parses: a four byte
    // header (version, one byte map number, width, height) followed by 16 bit wall words, encrypted
    // with BuxConvert and then MapFileEncrypt (the exact inverse of the load path).
    const BYTE Version = 0;
    const BYTE Width   = 255;
    const BYTE Height  = 255;

    const std::size_t plainSize = Data::Terrain::AttributeHeaderSize + (TERRAIN_SIZE * TERRAIN_SIZE * sizeof(WORD));
    std::vector<BYTE> plain(plainSize, 0);
    plain[0] = Version;
    plain[1] = static_cast<BYTE>(iMap);
    plain[2] = Width;
    plain[3] = Height;

    for (int i = 0; i < TERRAIN_SIZE * TERRAIN_SIZE; ++i)
    {
        const std::size_t offset = Data::Terrain::AttributeHeaderSize + (static_cast<std::size_t>(i) * sizeof(WORD));
        plain[offset]            = static_cast<BYTE>(TerrainWall[i] & 0xFF);
        plain[offset + 1]        = static_cast<BYTE>((TerrainWall[i] >> 8) & 0xFF);
    }

    BuxConvert(plain.data(), static_cast<int>(plain.size()));

    std::vector<BYTE> encrypted(plain.size(), 0);
    MapFileEncrypt(encrypted.data(), plain.data(), static_cast<int>(plain.size()));

    const bool written = fwrite(encrypted.data(), encrypted.size(), 1, fp) == 1;
    fclose(fp);
    return written;
}

void AddTerrainAttribute(int x, int y, BYTE att)
{
    if (x < 0 || x >= TERRAIN_SIZE || y < 0 || y >= TERRAIN_SIZE)
        return;
    int iIndex = (x + (y * TERRAIN_SIZE));
    if ((att & TW_HEIGHT) && !(TerrainWall[iIndex] & TW_HEIGHT))
        Render::Terrain::VisibilityRuntime::InvalidateVertex(x, y);
    TerrainWall[iIndex] |= att;
}

void SubTerrainAttribute(int x, int y, BYTE att)
{
    if (x < 0 || x >= TERRAIN_SIZE || y < 0 || y >= TERRAIN_SIZE)
        return;
    int iIndex = (x + (y * TERRAIN_SIZE));

    if ((att & TW_HEIGHT) && (TerrainWall[iIndex] & TW_HEIGHT))
        Render::Terrain::VisibilityRuntime::InvalidateVertex(x, y);
    TerrainWall[iIndex] ^= (TerrainWall[iIndex] & att);
}

void AddTerrainAttributeRange(int x, int y, int dx, int dy, BYTE att, BYTE Add)
{
    for (int j = 0; j < dy; ++j)
    {
        for (int i = 0; i < dx; ++i)
        {
            if (Add)
            {
                AddTerrainAttribute(x + i, y + j, att);
            }
            else
            {
                SubTerrainAttribute(x + i, y + j, att);
            }
        }
    }
}

void SetTerrainWaterState(std::list<int>& terrainIndex, int state)
{
    if (state == 0)
    {
        terrainIndex.clear();
        for (int i = 0; i < TERRAIN_SIZE * TERRAIN_SIZE; ++i)
        {
            if ((TerrainWall[i] & TW_WATER) == TW_WATER)
            {
                if (TerrainWall[i] & TW_HEIGHT)
                    Render::Terrain::VisibilityRuntime::InvalidateVertex(i % TERRAIN_SIZE, i / TERRAIN_SIZE);
                TerrainWall[i] = 0;
                terrainIndex.push_back(i);
            }
        }
    }
    else
    {
        for (std::list<int>::iterator iter = terrainIndex.begin(); iter != terrainIndex.end(); ++iter)
        {
            int index = *iter;
            if (index >= 0 && index < TERRAIN_SIZE * TERRAIN_SIZE)
            {
                TerrainWall[index] = TW_WATER;
            }
        }
    }
}

int OpenTerrainMapping(wchar_t* FileName)
{
    InitTerrainMappingLayer();
    auto bytes = ReadEncryptedTerrainFile(FileName);
    if (!bytes)
        return -1;
    const int iMapNumber =
        Data::Terrain::ParseMapping(*bytes, TerrainMappingLayer1, TerrainMappingLayer2, TerrainMappingAlpha);
    if (iMapNumber < 0)
        return -1;

    TerrainGrassEnable = true;

    if (gMapManager.InChaosCastle() || gMapManager.InBattleCastle())
    {
        TerrainGrassEnable = false;
    }

    return iMapNumber;
}

bool SaveTerrainMapping(wchar_t* FileName, int iMapNumber)
{
    FILE* fp = _wfopen(FileName, L"wb");
    if (!fp)
        return false;  // #MG-08: reject failed open before any fwrite
    BYTE Version = 0;
    fwrite(&Version, 1, 1, fp);
    fwrite(&iMapNumber, 1, 1, fp);
    fwrite(TerrainMappingLayer1, TERRAIN_SIZE * TERRAIN_SIZE, 1, fp);
    fwrite(TerrainMappingLayer2, TERRAIN_SIZE * TERRAIN_SIZE, 1, fp);
    for (int i = 0; i < TERRAIN_SIZE * TERRAIN_SIZE; i++)
    {
        auto Alpha = (unsigned char)(TerrainMappingAlpha[i] * 255.f);
        fwrite(&Alpha, 1, 1, fp);
    }
    fclose(fp);

    {
        fp = _wfopen(FileName, L"rb");
        if (fp == NULL)
        {
            return false;
        }
        if (fseek(fp, 0, SEEK_END) != 0)
        {
            fclose(fp);
            return false;
        }
        long EncBytes = ftell(fp);
        if (EncBytes <= 0 || fseek(fp, 0, SEEK_SET) != 0)
        {
            fclose(fp);
            return false;
        }
        auto*  EncData   = new unsigned char[static_cast<size_t>(EncBytes)];
        size_t readBytes = fread(EncData, 1, static_cast<size_t>(EncBytes), fp);
        fclose(fp);
        if (readBytes != static_cast<size_t>(EncBytes))
        {
            delete[] EncData;
            return false;
        }

        int DataBytes = MapFileEncrypt(NULL, EncData, EncBytes);
        if (DataBytes <= 0)
        {
            delete[] EncData;
            return false;
        }
        auto* Data = new unsigned char[static_cast<size_t>(DataBytes)];
        MapFileEncrypt(Data, EncData, EncBytes);
        delete[] EncData;

        fp = _wfopen(FileName, L"wb");
        if (fp == NULL)
        {
            delete[] Data;
            return false;
        }
        const bool ok = (fwrite(Data, static_cast<size_t>(DataBytes), 1, fp) == 1);
        fclose(fp);
        delete[] Data;
        if (!ok)
        {
            return false;
        }
    }
    return true;
}

/*
#ifndef BATTLE_CASTLE
    void CreateGround(int Type,int x,int y,float Angle)
    {
        for(int i=0;i<MAX_GROUNDS;i++)
        {
            GROUND *o = &Grounds[i];
            if(!o->Live)
            {
                o->Live  = true;
                o->Type  = Type;
                o->x     = x;
                o->y     = y;
                o->Angle = (unsigned char)(Angle/360.f*255.f);
                return;
            }
        }
    }

    void DeleteGround(int x,int y)
    {
        for(int i=0;i<MAX_GROUNDS;i++)
        {
            GROUND *o = &Grounds[i];
            if(o->Live)
            {
                if(o->x==x && o->y==y) o->Live = false;
            }
        }
    }

    void RenderGrounds()
    {
        for(int i=0;i<MAX_GROUNDS;i++)
        {
            GROUND *o = &Grounds[i];
            if(o->Live)
            {
                float Angle = (float)o->Angle/255.f*360.f;
                RenderTerrainBitmap(BITMAP_CURSOR+6,o->x,o->y,Angle);
            }
        }
    }
#endif// BATTLE_CASTLE
*/
