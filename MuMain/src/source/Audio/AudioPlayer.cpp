#include "stdafx.h"
#include "Audio/AudioPlayer.h"
#include "Core/Platform/PathResolve.h"

#include "Data/GameConfig/GameConfig.h"
#include "App/Platform/Windows/Winmain.h"

#include <SDL3/SDL.h>
#include <SDL3_mixer/SDL_mixer.h>

#include <cstring>
#include <string>

extern bool Destroy;

namespace
{
MIX_Mixer*  g_Mixer              = nullptr;
MIX_Track*  g_MusicTrack         = nullptr;
MIX_Audio*  g_CurrentAudio       = nullptr;
bool        g_IsAudioInitialized = false;
std::string g_CurrentPath;

bool IsReady()
{
    return g_Mixer != nullptr && g_MusicTrack != nullptr;
}

void ReleaseCurrentAudio()
{
    if (g_CurrentAudio)
    {
        MIX_DestroyAudio(g_CurrentAudio);
        g_CurrentAudio = nullptr;
    }
    g_CurrentPath.clear();
}

void StopAndClearCurrentTrack()
{
    MIX_StopTrack(g_MusicTrack, 0);
    // Unbind before releasing: the track keeps a pointer to the audio
    // even when stopped, and ReleaseCurrentAudio destroys it.
    MIX_SetTrackAudio(g_MusicTrack, nullptr);
    ReleaseCurrentAudio();
}

bool LoadAndStartMusic(const char* path)
{
#ifdef _WIN32
    MIX_Audio* audio = MIX_LoadAudio(g_Mixer, path, /*predecode=*/false);
#else
    // Music paths are Windows-spelled (backslashes, mixed case); resolve
    // them against the case-sensitive filesystem.
    MIX_Audio* audio = MIX_LoadAudio(g_Mixer, MuResolvePath(path).c_str(), /*predecode=*/false);
#endif
    if (!audio)
        return false;

    if (!MIX_SetTrackAudio(g_MusicTrack, audio))
    {
        MIX_DestroyAudio(audio);
        return false;
    }

    ReleaseCurrentAudio();

    // Match the legacy wzAudioPlay(name, 1) semantics: play once.
    if (!MIX_PlayTrack(g_MusicTrack, 0))
    {
        // Drop the track's reference before releasing the newly loaded audio.
        MIX_SetTrackAudio(g_MusicTrack, nullptr);
        MIX_DestroyAudio(audio);
        return false;
    }

    g_CurrentAudio = audio;
    g_CurrentPath  = path;
    return true;
}
}

namespace AudioPlayer
{
int ClampVolume(int level)
{
    if (level < MinVolumeLevel || level > MaxVolumeLevel)
        return DefaultVolumeLevel;
    return level;
}

void Initialize()
{
    if (IsReady())
        return;

    if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
        return;

    if (!MIX_Init())
    {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }

    g_Mixer = MIX_CreateMixerDevice(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK, nullptr);
    if (!g_Mixer)
    {
        MIX_Quit();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }

    g_MusicTrack = MIX_CreateTrack(g_Mixer);
    if (!g_MusicTrack)
    {
        MIX_DestroyMixer(g_Mixer);
        g_Mixer = nullptr;
        MIX_Quit();
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return;
    }

    g_IsAudioInitialized = true;
    SetMusicVolume(GameConfig::GetInstance().GetMusicVolume());
}

void Shutdown()
{
    if (!g_IsAudioInitialized)
        return;

    // Order matters: the track holds a pointer to g_CurrentAudio, so the
    // track must be destroyed before its audio (otherwise we leave the
    // track briefly pointed at freed memory).  The mixer goes last since
    // both the track and the audio were created against it.
    if (g_MusicTrack)
    {
        MIX_DestroyTrack(g_MusicTrack);
        g_MusicTrack = nullptr;
    }

    ReleaseCurrentAudio();

    if (g_Mixer)
    {
        MIX_DestroyMixer(g_Mixer);
        g_Mixer = nullptr;
    }

    g_IsAudioInitialized = false;
    MIX_Quit();
    SDL_QuitSubSystem(SDL_INIT_AUDIO);
}

void SetMusicVolume(int level)
{
    if (!IsReady())
        return;
    const float gain = static_cast<float>(ClampVolume(level)) / static_cast<float>(MaxVolumeLevel);
    MIX_SetTrackGain(g_MusicTrack, gain);
}

MIX_Mixer* GetMixer()
{
    return g_Mixer;
}
}

// ---------------------------------------------------------------------------
// Legacy free-function wrappers (declared in Winmain.h).
// Preserved verbatim semantics — gating on m_MusicOnOff and Destroy, plus
// the "no-op if same track is already loaded" behavior.
// ---------------------------------------------------------------------------

void StopMusic()
{
    if (!m_MusicOnOff)
        return;
    if (!IsReady())
        return;
    StopAndClearCurrentTrack();
}

void StopMp3(const char* Name, BOOL bEnforce)
{
    if (Name == nullptr || Name[0] == '\0')
        return;
    if (!m_MusicOnOff && !bEnforce)
        return;
    if (!IsReady())
        return;
    if (g_CurrentPath.empty())
        return;

    if (std::strcmp(Name, g_CurrentPath.c_str()) == 0)
    {
        StopAndClearCurrentTrack();
    }
}

void PlayMp3(const char* Name, BOOL bEnforce)
{
    if (Name == nullptr || Name[0] == '\0')
        return;
    if (Destroy)
        return;
    if (!m_MusicOnOff && !bEnforce)
        return;
    if (!IsReady())
        return;

    if (g_CurrentPath == Name)
        return;

    // Stop and clear the prior track before swapping (matches wzAudio
    // WZAOPT_STOPBEFOREPLAY and prevents stale g_CurrentPath on load failure).
    StopAndClearCurrentTrack();

    LoadAndStartMusic(Name);
}

bool IsEndMp3()
{
    if (!IsReady())
        return false;
    if (!g_CurrentAudio)
        return false;
    return !MIX_TrackPlaying(g_MusicTrack);
}

int GetMp3PlayPosition()
{
    if (!IsReady() || !g_CurrentAudio)
        return 0;
    if (!MIX_TrackPlaying(g_MusicTrack))
        return 0;

    const Sint64 durationFrames = MIX_GetAudioDuration(g_CurrentAudio);
    const Sint64 playbackFrames = MIX_GetTrackPlaybackPosition(g_MusicTrack);
    if (durationFrames <= 0 || playbackFrames <= 0)
        return 0;

    const Sint64 playbackPercent = (playbackFrames * 100) / durationFrames;
    if (playbackPercent > 100)
        return 100;
    return static_cast<int>(playbackPercent);
}
