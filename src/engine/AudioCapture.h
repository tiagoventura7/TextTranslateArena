// TextTranslateArena - audio input capture (miniaudio)
// MIT License - (c) 2026 Tiago Ventura
#pragma once
#include <atomic>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace tta
{
struct AudioDeviceEntry
{
	std::string name;
	int kind = 0;       // 0 = default input, 1 = specific input device, 2 = system output loopback (Windows)
	int maIndex = -1;   // index into the miniaudio capture device list
};

// Global list of selectable inputs, enumerated once (first call) and kept stable
// so that the FFGL option parameter indices stay valid.
const std::vector< AudioDeviceEntry >& GetAudioDevices();

class AudioCapture
{
public:
	static constexpr int kSampleRate = 16000;

	AudioCapture();
	~AudioCapture();

	// deviceIndex is an index into GetAudioDevices(). Returns false on failure (see LastError()).
	bool Start( int deviceIndex );
	void Stop();
	bool IsRunning() const { return running; }
	int CurrentDevice() const { return currentDevice; }
	std::string LastError() const;

	// Moves all captured samples (16 kHz mono float) into `out` (appends).
	void Drain( std::vector< float >& out );

	void SetGain( float g ) { gain = g; }
	float Level() const { return level.load(); }// smoothed RMS 0..1

	// Feeds samples manually (used by tests / when no device).
	void Push( const float* samples, size_t n );

private:
	struct Impl;
	std::unique_ptr< Impl > impl;
	std::atomic< bool > running{ false };
	std::atomic< float > gain{ 1.0f };
	std::atomic< float > level{ 0.0f };
	int currentDevice = -1;

	mutable std::mutex bufMutex;
	std::vector< float > buffer;
	std::string lastError;

	friend void CaptureCallback( void*, void*, const void*, unsigned int );
	void OnSamples( const float* in, unsigned int frames );
};

}// namespace tta
