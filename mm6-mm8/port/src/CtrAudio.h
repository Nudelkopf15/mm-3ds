#pragma once
// Sound for the 3DS: effects on the DSP's channels, music decoded on the system core.
#include <functional>
#include <memory>

#include "Media/AudioDataSource.h"
#include "Media/AudioSample.h"
#include "Media/AudioTrack.h"

constexpr float MAX_SOUND_DIST = 60000.0f;

struct CtrListener {
    void SetListenerPosition(float x, float y, float z);
    void SetOrientation(float yaw, float pitch);
};
extern CtrListener *provider;

struct CtrAudioStats {
    size_t cachedBytes = 0; // Decoded effects in memory.
    int channels = 0; // Effects playing right now.
    float decodeShare = 0; // Share of the playing time that decoding the music took.
    int underruns = 0; // How often the music ran dry.
    int musicCore = -1;
};

/** @return False if there is no sound. That's normal if the console's DSP program wasn't dumped yet. */
bool ctrAudioInit();
void ctrAudioExit();
void ctrAudioFrame(); // Once per picture.
CtrAudioStats ctrAudioStats();

/** @param load Gets called whenever the sound is needed and isn't in memory, returns a WAV file and what size that has unpacked (0 if it isn't packed). */
PAudioDataSource CreateCtrSound(std::function<Blob(size_t *unpackedSize)> load);
PAudioSample CreateAudioSample();
PAudioTrack CreateAudioTrack(Blob mp3);
