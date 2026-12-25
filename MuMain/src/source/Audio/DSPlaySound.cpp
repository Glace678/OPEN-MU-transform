///////////////////////////////////////////////////////////////////////////////
// DirectX Sound
///////////////////////////////////////////////////////////////////////////////

//-----------------------------------------------------------------------------
// File: PlaySound.cpp
//
// Desc: DirectSound support for how to load a wave file and play it using a
//       static DirectSound buffer.
//
// Copyright (c) 1999 Microsoft Corp. All rights reserved.
//-----------------------------------------------------------------------------

#include "stdafx.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <memory>
#include <mutex>
#include <vector>

#ifdef _WIN32
#include <objbase.h>
#include <dsound.h>
#endif
#include "Audio/ComInitialization.h"
#include "Audio/DSWaveIO.h"
#include "Engine/Object/ZzzCharacter.h"
#include "Audio/DSPlaySound.h"

#ifdef _WIN32  // ---- Windows: the DirectSound implementation ----------------

namespace
{
constexpr std::size_t kBufferNameLength = 64;

template <typename T> struct ComReleaser
{
    void operator()(T* pointer) const noexcept
    {
        if (pointer != nullptr)
        {
            pointer->Release();
        }
    }
};

template <typename T> using ComPtr = std::unique_ptr<T, ComReleaser<T>>;

HRESULT Attach3DBuffer(IDirectSoundBuffer* buffer, ComPtr<IDirectSound3DBuffer>& outBuffer3D, const wchar_t* filename,
                       int channel)
{
    IDirectSound3DBuffer* raw3D = nullptr;
    const HRESULT         hr = buffer->QueryInterface(IID_IDirectSound3DBuffer, reinterpret_cast<void**>(&raw3D));
    if (FAILED(hr))
    {
        g_ErrorReport.Write(L"CreateStaticBuffer - QueryInterface 3D failed for %ls channel %d (0x%08X)\r\n", filename,
                            channel, hr);
        return hr;
    }

    outBuffer3D.reset(raw3D);
    outBuffer3D->SetPosition(-2.f, 0.f, 2.f, DS3D_IMMEDIATE);
    return S_OK;
}

struct SoundBufferEntry
{
    std::array<ComPtr<IDirectSoundBuffer>, MAX_CHANNEL>   buffers{};
    std::array<ComPtr<IDirectSound3DBuffer>, MAX_CHANNEL> buffers3D{};
    std::array<OBJECT*, MAX_CHANNEL>                      attachedObjects{};
    std::array<wchar_t, kBufferNameLength>                name{};
    int                                                   activeChannel = 0;
    int                                                   maxChannels   = 0;
    bool                                                  enable3D      = false;
    std::vector<std::uint8_t>                             waveData{};
    DWORD                                                 waveDataSize = 0;
};

class DirectSoundManager
{
public:
    HRESULT Initialize(HWND windowHandle);
    void    Shutdown();

    void SetEnabled(bool enabled);
    bool IsEnabled() const;

    void Set3DEnabled(bool enabled);
    bool Is3DEnabled() const;

    HRESULT LoadWaveFile(ESound bufferId, const wchar_t* filename, int maxChannel, bool enable3D);
    HRESULT ReleaseBuffer(ESound bufferId);
    void    ReleaseAllBuffers();

    HRESULT PlayBuffer(ESound bufferId, OBJECT* object, bool looped);
    void    StopBuffer(ESound bufferId, bool resetPosition);
    void    StopAll();

    HRESULT RestoreBuffers(int bufferId, int channel);
    void    SetVolume(ESound bufferId, long volume);
    void    SetMasterVolume(long volume);

    void Update3DPositions();

private:
    HRESULT InitializeDevice(HWND windowHandle);
    HRESULT CreateStaticBuffer(SoundBufferEntry& entry, ESound bufferId, const wchar_t* filename, bool enable3D);
    HRESULT CopyWaveDataToBuffer(SoundBufferEntry& entry, int bufferId, int channel);
    HRESULT RestoreBuffersLocked(int bufferId, int channel);
    void    StopBufferLocked(ESound bufferId, bool resetPosition);
    void    ResetEntry(SoundBufferEntry& entry);
    void    SetVolumeInternal(ESound bufferId, long volume);
    bool    IsValidBufferIndex(int bufferId) const noexcept;
    bool    IsValidChannelIndex(int channel) const noexcept;
    IDirectSoundBuffer*   GetBuffer(int bufferId, int channel) const noexcept;
    IDirectSound3DBuffer* Get3DBuffer(int bufferId, int channel) const noexcept;
    void                  EnsureCoInitialized();
    void                  CoUninitializeIfNeeded();

    mutable std::mutex                       mutex_;
    ComPtr<IDirectSound>                     device_;
    ComPtr<IDirectSound3DListener>           listener_;
    std::array<SoundBufferEntry, MAX_BUFFER> entries_{};
    Audio::ComInitialization                 comInitialization_;
    std::uint32_t                            bufferBytes_   = 0;
    bool                                     enableSound_   = false;
    bool                                     enable3DSound_ = false;
    int                                      loadCount_     = 0;
    long                                     masterVolume_  = 0L;
};

DirectSoundManager& Manager()
{
    static DirectSoundManager instance;
    return instance;
}

HRESULT DirectSoundManager::Initialize(HWND windowHandle)
{
    std::lock_guard lock(mutex_);

    if (device_)
    {
        enableSound_ = true;
        return S_OK;
    }

    EnsureCoInitialized();
    const HRESULT result = InitializeDevice(windowHandle);
    if (FAILED(result))
        CoUninitializeIfNeeded();
    return result;
}

HRESULT DirectSoundManager::InitializeDevice(HWND windowHandle)
{
    IDirectSound* rawDevice = nullptr;
    HRESULT       hr        = DirectSoundCreate(nullptr, &rawDevice, nullptr);
    if (FAILED(hr))
    {
        g_ErrorReport.Write(L"InitDirectSound - DirectSoundCreate failed (0x%08X)\r\n", hr);
        return hr;
    }
    device_.reset(rawDevice);

    hr = device_->SetCooperativeLevel(windowHandle, DSSCL_PRIORITY);
    if (FAILED(hr))
    {
        g_ErrorReport.Write(L"InitDirectSound - SetCooperativeLevel failed (0x%08X)\r\n", hr);
        device_.reset();
        return hr;
    }

    DSBUFFERDESC desc{};
    desc.dwSize  = sizeof(DSBUFFERDESC);
    desc.dwFlags = DSBCAPS_CTRL3D | DSBCAPS_PRIMARYBUFFER;

    IDirectSoundBuffer* rawPrimary = nullptr;
    hr                             = device_->CreateSoundBuffer(&desc, &rawPrimary, nullptr);
    if (FAILED(hr))
    {
        g_ErrorReport.Write(L"InitDirectSound - CreateSoundBuffer failed (0x%08X)\r\n", hr);
        device_.reset();
        return hr;
    }
    ComPtr<IDirectSoundBuffer> primaryBuffer(rawPrimary);

    WAVEFORMATEX format{};
    format.wFormatTag      = WAVE_FORMAT_PCM;
    format.nChannels       = 2;
    format.nSamplesPerSec  = 22050;
    format.wBitsPerSample  = 16;
    format.nBlockAlign     = (format.wBitsPerSample / 8) * format.nChannels;
    format.nAvgBytesPerSec = format.nSamplesPerSec * format.nBlockAlign;

    hr = primaryBuffer->SetFormat(&format);
    if (FAILED(hr))
    {
        g_ErrorReport.Write(L"InitDirectSound - SetFormat failed (0x%08X)\r\n", hr);
        primaryBuffer.reset();
        device_.reset();
        return hr;
    }

    IDirectSound3DListener* rawListener = nullptr;
    hr = primaryBuffer->QueryInterface(IID_IDirectSound3DListener, reinterpret_cast<void**>(&rawListener));
    if (FAILED(hr))
    {
        g_ErrorReport.Write(L"InitDirectSound - QueryInterface listener failed (0x%08X)\r\n", hr);
        primaryBuffer.reset();
        device_.reset();
        return hr;
    }
    listener_.reset(rawListener);

    for (auto& entry : entries_)
    {
        ResetEntry(entry);
    }

    bufferBytes_ = 0;
    enableSound_ = true;
    return S_OK;
}

void DirectSoundManager::Shutdown()
{
    std::lock_guard lock(mutex_);

    ReleaseAllBuffers();
    listener_.reset();
    device_.reset();
    enableSound_   = false;
    enable3DSound_ = false;
    CoUninitializeIfNeeded();
}

void DirectSoundManager::SetEnabled(bool enabled)
{
    std::lock_guard lock(mutex_);
    enableSound_ = enabled;
}

bool DirectSoundManager::IsEnabled() const
{
    std::lock_guard lock(mutex_);
    return enableSound_;
}

void DirectSoundManager::Set3DEnabled(bool enabled)
{
    std::lock_guard lock(mutex_);
    enable3DSound_ = enabled;
}

bool DirectSoundManager::Is3DEnabled() const
{
    std::lock_guard lock(mutex_);
    return enable3DSound_;
}

HRESULT DirectSoundManager::LoadWaveFile(ESound bufferId, const wchar_t* filename, int maxChannel, bool enable3D)
{
    if (!IsValidBufferIndex(bufferId))
    {
        return E_INVALIDARG;
    }

    const int clampedChannels = std::clamp(maxChannel, 1, MAX_CHANNEL);

    std::lock_guard lock(mutex_);
    if (!enableSound_)
    {
        return E_FAIL;
    }

    auto& entry = entries_[bufferId];
    if (entry.maxChannels > 0)
    {
        return S_FALSE;
    }

    const bool enable3DBuffer = enable3D && enable3DSound_;
    entry.activeChannel       = 0;
    entry.maxChannels         = clampedChannels;
    entry.enable3D            = enable3DBuffer;

    HRESULT hr = CreateStaticBuffer(entry, bufferId, filename, enable3DBuffer);
    if (FAILED(hr))
    {
        ResetEntry(entry);
        return hr;
    }
    entry.name.fill(L'\0');
    if (filename != nullptr)
    {
        wcsncpy_s(entry.name.data(), entry.name.size(), filename, _TRUNCATE);
    }

    ++loadCount_;
    SetVolumeInternal(bufferId, masterVolume_);

    return S_OK;
}

HRESULT DirectSoundManager::ReleaseBuffer(ESound bufferId)
{
    if (!IsValidBufferIndex(bufferId))
    {
        return E_INVALIDARG;
    }

    std::lock_guard lock(mutex_);
    auto&           entry     = entries_[bufferId];
    const bool      wasLoaded = entry.maxChannels > 0;
    ResetEntry(entry);
    if (wasLoaded && loadCount_ > 0)
    {
        --loadCount_;
    }
    return S_OK;
}

void DirectSoundManager::ReleaseAllBuffers()
{
    for (int i = 0; i < MAX_BUFFER; ++i)
    {
        ResetEntry(entries_[i]);
    }
    loadCount_ = 0;
}

HRESULT DirectSoundManager::PlayBuffer(ESound bufferId, OBJECT* object, bool looped)
{
    if (!IsValidBufferIndex(bufferId))
    {
        return E_INVALIDARG;
    }

    std::lock_guard lock(mutex_);
    if (!enableSound_)
    {
        return E_FAIL;
    }

    auto& entry = entries_[bufferId];
    if (entry.maxChannels == 0)
    {
        return E_FAIL;
    }

    const int currentChannel = entry.activeChannel % entry.maxChannels;
    entry.activeChannel      = (entry.activeChannel + 1) % entry.maxChannels;

    IDirectSoundBuffer* buffer = GetBuffer(bufferId, currentChannel);
    if (buffer == nullptr)
    {
        return E_FAIL;
    }

    HRESULT hr = RestoreBuffersLocked(bufferId, currentChannel);
    if (FAILED(hr))
    {
        return hr;
    }

    const DWORD flags = looped ? DSBPLAY_LOOPING : 0;
    hr                = buffer->Play(0, 0, flags);
    if (FAILED(hr))
    {
        g_ConsoleDebug->Write(MCD_ERROR, L"DirectSoundManager::PlayBuffer failed for %d (0x%08X)", bufferId, hr);
        return hr;
    }

    if (entry.enable3D)
    {
        entry.attachedObjects[currentChannel] = object;
    }

    return S_OK;
}

void DirectSoundManager::StopBuffer(ESound bufferId, bool resetPosition)
{
    if (!IsValidBufferIndex(bufferId))
    {
        return;
    }

    std::lock_guard lock(mutex_);
    StopBufferLocked(bufferId, resetPosition);
}

void DirectSoundManager::StopBufferLocked(ESound bufferId, bool resetPosition)
{
    // NOTE: Assumes caller holds the mutex.
    auto& entry = entries_[bufferId];
    for (int channel = 0; channel < entry.maxChannels; ++channel)
    {
        IDirectSoundBuffer* buffer = GetBuffer(bufferId, channel);
        if (buffer == nullptr)
        {
            continue;
        }

        buffer->Stop();
        if (resetPosition)
        {
            buffer->SetCurrentPosition(0);
        }
    }
}

void DirectSoundManager::StopAll()
{
    std::lock_guard lock(mutex_);
    for (int bufferIndex = 0; bufferIndex < MAX_BUFFER; ++bufferIndex)
    {
        StopBufferLocked(static_cast<ESound>(bufferIndex), true);
    }
}

HRESULT DirectSoundManager::RestoreBuffers(int bufferId, int channel)
{
    std::lock_guard lock(mutex_);
    return RestoreBuffersLocked(bufferId, channel);
}

HRESULT DirectSoundManager::RestoreBuffersLocked(int bufferId, int channel)
{
    // NOTE: Assumes caller holds the mutex.
    if (!IsValidBufferIndex(bufferId) || !IsValidChannelIndex(channel))
    {
        return E_INVALIDARG;
    }

    IDirectSoundBuffer* buffer = GetBuffer(bufferId, channel);
    if (buffer == nullptr)
    {
        return S_OK;
    }

    DWORD   status = 0;
    HRESULT hr     = buffer->GetStatus(&status);
    if (FAILED(hr))
    {
        return hr;
    }

    if ((status & DSBSTATUS_BUFFERLOST) == 0)
    {
        return S_OK;
    }

    // A device may remain unavailable for many frames after losing focus.
    // Never sleep inside PlayBuffer's mutex. A later play request can retry;
    // successful restoration still copies the cached PCM (no file I/O).
    hr = buffer->Restore();

    if (SUCCEEDED(hr))
    {
        auto& entry = entries_[bufferId];
        hr          = CopyWaveDataToBuffer(entry, bufferId, channel);
        if (FAILED(hr))
        {
            g_ErrorReport.Write(L"RestoreBuffers - CopyWaveDataToBuffer failed for %d channel %d (0x%08X)\r\n",
                                bufferId, channel, hr);
            return hr;
        }
    }

    return hr;
}

void DirectSoundManager::SetVolume(ESound bufferId, long volume)
{
    if (!IsValidBufferIndex(bufferId))
    {
        return;
    }

    std::lock_guard lock(mutex_);
    SetVolumeInternal(bufferId, volume);
}

void DirectSoundManager::SetMasterVolume(long volume)
{
    std::lock_guard lock(mutex_);
    masterVolume_ = std::clamp<long>(volume, DSBVOLUME_MIN, DSBVOLUME_MAX);
    for (int bufferIndex = 0; bufferIndex < MAX_BUFFER; ++bufferIndex)
    {
        SetVolumeInternal(static_cast<ESound>(bufferIndex), masterVolume_);
    }
}

void DirectSoundManager::Update3DPositions()
{
    if (Hero == nullptr)
    {
        return;
    }

    std::lock_guard lock(mutex_);
    if (!enableSound_ || !enable3DSound_)
    {
        return;
    }
    vec3_t          angle{};
    float           rotation[3][4];
    Vector(0.f, 0.f, g_Camera.Angle[2], angle);
    AngleMatrix(angle, rotation);

    for (int bufferIndex = 0; bufferIndex < MAX_BUFFER; ++bufferIndex)
    {
        auto& entry = entries_[bufferIndex];
        if (!entry.enable3D)
        {
            continue;
        }

        for (int channel = 0; channel < entry.maxChannels; ++channel)
        {
            OBJECT*               object   = entry.attachedObjects[channel];
            IDirectSound3DBuffer* buffer3D = Get3DBuffer(bufferIndex, channel);
            if (object == nullptr || buffer3D == nullptr)
            {
                continue;
            }

            vec3_t position;
            VectorCopy(object->Position, position);
            VectorSubtract(Hero->Object.Position, position, position);
            VectorRotate(position, rotation, position);
            VectorScale(position, 0.004f, position);
            buffer3D->SetPosition(-position[0], 0.f, -position[1], DS3D_IMMEDIATE);
        }
    }
}

HRESULT DirectSoundManager::CreateStaticBuffer(SoundBufferEntry& entry, ESound bufferId, const wchar_t* filename,
                                               bool enable3D)
{
    if (!device_)
    {
        return E_FAIL;
    }

    std::unique_ptr<waveIO> waveFile = std::make_unique<waveIO>(waveIO::Mode::Input);
    if (!waveFile->LoadWaveHeader(filename))
    {
        g_ErrorReport.Write(L"CreateStaticBuffer - Failed to load %ls\r\n", filename);
        return E_FAIL;
    }

    const WAVEFORMATEX format   = waveFile->GetWaveFormatEx();
    const DWORD        dataSize = waveFile->GetDataSize();
    bufferBytes_                = dataSize;

    std::vector<std::uint8_t> waveData(dataSize);
    const bool waveReadSucceeded = waveFile->ReadWaveData(reinterpret_cast<char*>(waveData.data()), dataSize);
    if (!waveReadSucceeded)
    {
        g_ErrorReport.Write(L"CreateStaticBuffer - ReadWaveData failed for %ls\r\n", filename);
        return E_FAIL;
    }

    DSBUFFERDESC desc{};
    desc.dwSize        = sizeof(DSBUFFERDESC);
    desc.dwBufferBytes = dataSize;
    desc.lpwfxFormat   = const_cast<WAVEFORMATEX*>(&format);

    if (enable3D)
    {
        desc.dwFlags = DSBCAPS_LOCHARDWARE | DSBCAPS_CTRL3D | DSBCAPS_STATIC;
    }
    else
    {
        desc.dwFlags = DSBCAPS_CTRLPAN | DSBCAPS_CTRLVOLUME | DSBCAPS_CTRLFREQUENCY | DSBCAPS_STATIC;
    }

    IDirectSoundBuffer* rawBuffer = nullptr;
    HRESULT             hr        = device_->CreateSoundBuffer(&desc, &rawBuffer, nullptr);
    if (FAILED(hr))
    {
        g_ErrorReport.Write(L"CreateStaticBuffer - CreateSoundBuffer failed for %ls (0x%08X)\r\n", filename, hr);
        return hr;
    }

    entry.buffers[0].reset(rawBuffer);
    if (enable3D)
    {
        hr = Attach3DBuffer(entry.buffers[0].get(), entry.buffers3D[0], filename, 0);
        if (FAILED(hr))
        {
            entry.buffers[0].reset();
            return hr;
        }
    }

    entry.waveData     = std::move(waveData);
    entry.waveDataSize = dataSize;

    hr = CopyWaveDataToBuffer(entry, bufferId, 0);
    if (FAILED(hr))
    {
        entry.buffers[0].reset();
        entry.buffers3D[0].reset();
        entry.waveData.clear();
        entry.waveDataSize = 0;
        return hr;
    }

    for (int channel = 1; channel < entry.maxChannels; ++channel)
    {
        IDirectSoundBuffer* duplicate = nullptr;
        hr                            = device_->DuplicateSoundBuffer(entry.buffers[0].get(), &duplicate);
        if (FAILED(hr))
        {
            g_ErrorReport.Write(L"CreateStaticBuffer - DuplicateSoundBuffer failed for %ls channel %d (0x%08X)\r\n",
                                filename, channel, hr);
            return hr;
        }

        entry.buffers[channel].reset(duplicate);
        if (enable3D)
        {
            hr = Attach3DBuffer(entry.buffers[channel].get(), entry.buffers3D[channel], filename, channel);
            if (FAILED(hr))
            {
                return hr;
            }
        }
    }

    return S_OK;
}

HRESULT DirectSoundManager::CopyWaveDataToBuffer(SoundBufferEntry& entry, int bufferId, int channel)
{
    if (entry.waveData.empty() || entry.waveDataSize == 0)
    {
        return E_FAIL;
    }

    IDirectSoundBuffer* buffer = GetBuffer(bufferId, channel);
    if (buffer == nullptr)
    {
        return E_FAIL;
    }

    std::uint8_t* part1     = nullptr;
    std::uint8_t* part2     = nullptr;
    DWORD         part1Size = 0;
    DWORD         part2Size = 0;
    HRESULT       hr        = buffer->Lock(0, entry.waveDataSize, reinterpret_cast<void**>(&part1), &part1Size,
                                           reinterpret_cast<void**>(&part2), &part2Size, 0);
    if (FAILED(hr))
    {
        return hr;
    }

    std::memcpy(part1, entry.waveData.data(), part1Size);
    if (part2 != nullptr && part2Size > 0)
    {
        std::memcpy(part2, entry.waveData.data() + part1Size, part2Size);
    }

    buffer->Unlock(part1, part1Size, part2, part2Size);
    return S_OK;
}

void DirectSoundManager::ResetEntry(SoundBufferEntry& entry)
{
    for (auto& buffer : entry.buffers)
    {
        buffer.reset();
    }
    for (auto& buffer3D : entry.buffers3D)
    {
        buffer3D.reset();
    }
    entry.attachedObjects.fill(nullptr);
    entry.name.fill(L'\0');
    entry.activeChannel = 0;
    entry.maxChannels   = 0;
    entry.enable3D      = false;
    entry.waveData.clear();
    entry.waveDataSize = 0;
}

void DirectSoundManager::SetVolumeInternal(ESound bufferId, long volume)
{
    // NOTE: Assumes caller holds the mutex.
    const long clamped = std::clamp<long>(volume, DSBVOLUME_MIN, DSBVOLUME_MAX);
    auto&      entry   = entries_[bufferId];
    for (int channel = 0; channel < entry.maxChannels; ++channel)
    {
        IDirectSoundBuffer* buffer = entry.buffers[channel].get();
        if (buffer != nullptr)
        {
            buffer->SetVolume(clamped);
        }
    }
}

bool DirectSoundManager::IsValidBufferIndex(int bufferId) const noexcept
{
    return bufferId >= 0 && bufferId < MAX_BUFFER;
}

bool DirectSoundManager::IsValidChannelIndex(int channel) const noexcept
{
    return channel >= 0 && channel < MAX_CHANNEL;
}

IDirectSoundBuffer* DirectSoundManager::GetBuffer(int bufferId, int channel) const noexcept
{
    if (!IsValidBufferIndex(bufferId) || !IsValidChannelIndex(channel))
    {
        return nullptr;
    }

    return entries_[bufferId].buffers[channel].get();
}

IDirectSound3DBuffer* DirectSoundManager::Get3DBuffer(int bufferId, int channel) const noexcept
{
    if (!IsValidBufferIndex(bufferId) || !IsValidChannelIndex(channel))
    {
        return nullptr;
    }

    return entries_[bufferId].buffers3D[channel].get();
}

void DirectSoundManager::EnsureCoInitialized()
{
    // A different apartment mode may already be active. Use the existing audio path without owning its COM count.
    (void)comInitialization_.Acquire([] { return CoInitializeEx(nullptr, COINIT_MULTITHREADED); });
}

void DirectSoundManager::CoUninitializeIfNeeded()
{
    (void)comInitialization_.Release([] { CoUninitialize(); });
}
}  // namespace

HRESULT InitDirectSound(HWND windowHandle)
{
    return Manager().Initialize(windowHandle);
}

void SetEnableSound(bool enabled)
{
    Manager().SetEnabled(enabled);
    if (!enabled)
    {
        Manager().StopAll();
    }
}

void FreeDirectSound()
{
    Manager().Shutdown();
}

void LoadWaveFile(ESound bufferId, const wchar_t* filename, int maxChannel, bool enable3D)
{
    Manager().LoadWaveFile(bufferId, filename, maxChannel, enable3D);
}

HRESULT ReleaseBuffer(int bufferId)
{
    return Manager().ReleaseBuffer(static_cast<ESound>(bufferId));
}

HRESULT RestoreBuffers(int bufferId, int channel)
{
    return Manager().RestoreBuffers(bufferId, channel);
}

HRESULT PlayBuffer(ESound bufferId, OBJECT* object, BOOL looped)
{
    return Manager().PlayBuffer(bufferId, object, looped != FALSE);
}

VOID StopBuffer(ESound bufferId, BOOL resetPosition)
{
    Manager().StopBuffer(bufferId, resetPosition != FALSE);
}

void AllStopSound()
{
    Manager().StopAll();
}

void SetVolume(int bufferId, long volume)
{
    Manager().SetVolume(static_cast<ESound>(bufferId), volume);
}

void SetMasterVolume(long volume)
{
    Manager().SetMasterVolume(volume);
}

void Set3DSoundPosition()
{
    Manager().Update3DPositions();
}

#endif  // _WIN32 (the non-Windows backend lives in SdlSfxPlayer.cpp)
