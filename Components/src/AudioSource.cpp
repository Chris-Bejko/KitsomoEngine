#include "AudioSource.h"
#include <iostream>
#include <algorithm>
#include "ComponentRegistry.h"
#include "AssetManager.h"

DECLARE_COMPONENT_RULES(AudioSource, false)
REGISTER_COMPONENT(AudioSource)
REGISTER_SERIALIZABLE_COMPONENT(AudioSource)

AudioSource::AudioSource()
    : sound(), audioFile(),
      volume(80.0f), isLooping(false), pitch(1.0f)
{
}

bool AudioSource::Init()
{
    Field("AudioFile", audioFile);
    Field("volume", volume);
    Field("isLooping", isLooping);
    Field("pitch", pitch);
    RefreshAudio();
    sound.setVolume(volume);
    sound.setLoop(isLooping);
    sound.setPitch(pitch);
    return true;
}

void AudioSource::update(float dt)
{
    // Update can be extended for future functionality like fade-in/fade-out
}
void AudioSource::SetAudio(const Audio& audio)
{
    Stop();

    audioFile = audio;

    RefreshAudio();
}

void AudioSource::RefreshAudio()
{
    Stop();

    if (!audioFile.HasPath())
    {
        sound.resetBuffer();
        return;
    }

    // Audio is responsible for loading itself.
    if (!audioFile.IsLoaded())
    {
        if (!audioFile.Load())
        {
            sound.resetBuffer();

            LOG_ERROR(
                "AudioSource failed to load audio: ",
                audioFile.GetPath());

            return;
        }
    }

    sf::SoundBuffer* buffer = audioFile.GetBuffer();

    if (buffer == nullptr)
    {
        sound.resetBuffer();

        LOG_ERROR(
            "AudioSource failed to resolve audio: ",
            audioFile.GetPath());

        return;
    }

    sound.setBuffer(*buffer);
    sound.setVolume(volume);
    sound.setLoop(isLooping);
    sound.setPitch(pitch);
}

void AudioSource::Play()
{
    sound.play();
}

void AudioSource::Pause()
{
    sound.pause();
}

void AudioSource::Stop()
{
    sound.stop();
}

void AudioSource::SetVolume(float volume)
{
    // Clamp volume between 0 and 100
    float clampedVolume = std::max(0.0f, std::min(100.0f, volume));
    sound.setVolume(clampedVolume);
}

void AudioSource::SetLoop(bool loop)
{
    sound.setLoop(loop);
}

void AudioSource::SetPitch(float pitch)
{
    // Pitch should be positive
    float validPitch = std::max(0.01f, pitch);
    sound.setPitch(validPitch);
}

float AudioSource::GetVolume() const
{
    return sound.getVolume();
}

bool AudioSource::IsPlaying() const
{
    return sound.getStatus() == sf::Sound::Playing;
}

bool AudioSource::IsLooping() const
{
    return sound.getLoop();
}

float AudioSource::GetPitch() const
{
    return sound.getPitch();
}

float AudioSource::GetDuration() const
{
    if (audioFile.IsLoaded())
    {
        sf::SoundBuffer* buffer = audioFile.GetBuffer();
        if (buffer)
            return buffer->getDuration().asSeconds();
    }
    return 0.0f;
}

float AudioSource::GetPlayingOffset() const
{
    return sound.getPlayingOffset().asSeconds();
}

void AudioSource::SetPlayingOffset(float offset)
{
    sound.setPlayingOffset(sf::seconds(offset));
}
    
void AudioSource::OnFieldChanged(const std::string& fieldName)
{
    if (fieldName == "AudioFile")
        RefreshAudio();
}