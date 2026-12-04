// TextTranslateArena - real-time speech-to-text engine (whisper.cpp)
// MIT License - (c) 2026 Tiago Ventura
#pragma once
#include "AudioCapture.h"
#include "TextUtils.h"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

struct whisper_context;
struct whisper_state;

namespace tta
{
// Supported languages (index = Resolume option value - 1; 0 = auto detect)
struct LanguageInfo
{
	const char* code;
	const char* label;
	const char* prompt;// short, well punctuated sentence in that language: nudges Whisper to punctuate/capitalise
};
const std::vector< LanguageInfo >& GetLanguages();

struct EngineConfig
{
	int model               = 1;   // index into GetModels(), or -1 = custom file
	std::string customModel;       // used when model == -1
	std::string language    = "pt";// "auto" or ISO code
	bool translate          = false;// translate speech to English
	int device              = 0;   // index into GetAudioDevices(), -1 = no capture (tests)
	float gain              = 1.0f;
	float sensitivity       = 0.5f;// voice activity sensitivity 0..1
	float stepSec           = 0.6f;// how often the live (partial) caption is refreshed
	int quality             = 1;   // 0 fast, 1 balanced, 2 accurate
	bool context            = true;// use previous sentences + glossary as context
	std::string glossary;
	bool paused             = false;
	int threads             = 0;   // 0 = auto
};

struct CaptionSnapshot
{
	uint64_t version = 0;
	std::vector< std::string > committed;// finished phrases, oldest first
	uint64_t committedTotal = 0;         // number of phrases committed since start (global id of committed.back() + 1)
	std::string partial;                 // phrase being spoken (revised live)
	double lastActivity = 0.0;           // seconds (Now()) of last text change
	std::string status;                  // human readable status ("" when listening normally)
	int statusKind   = 0;                // 0 = info, 1 = busy (loading/downloading), 2 = error
	float level      = 0.0f;
	bool listening   = false;
	std::string detectedLanguage;
	std::string uiLanguage = "en";
};

double Now();// monotonic seconds

class SpeechEngine
{
public:
	SpeechEngine();
	~SpeechEngine();

	void SetConfig( const EngineConfig& cfg );
	EngineConfig GetConfig() const;
	void Clear();

	CaptionSnapshot Snapshot() const;
	uint64_t Version() const { return version.load(); }

	// --- testing helpers ---
	AudioCapture& Capture() { return capture; }
	// Waits (blocking) until the engine is idle with a loaded model (or error). Returns false on timeout.
	bool WaitReady( double timeoutSec );
	// Forces finalisation of the current utterance (as if silence was detected).
	void Flush();

private:
	void Run();
	bool EnsureModel( const EngineConfig& cfg );
	void EnsureCapture( const EngineConfig& cfg );
	void ProcessAudio( const EngineConfig& cfg );
	struct Segment
	{
		std::string text;
		int64_t t0, t1;// centiseconds relative to window
		float noSpeech;
	};
	bool Transcribe( const EngineConfig& cfg, const std::vector< float >& pcm, bool final, std::vector< Segment >& out );
	void Commit( const EngineConfig& cfg, const std::string& text );
	void SetPartial( const std::string& text );
	void SetStatus( const std::string& s, int kind );
	std::string BuildPrompt( const EngineConfig& cfg ) const;
	std::string Tr( const char* en, const char* pt ) const;

	AudioCapture capture;
	TextCorrector corrector;
	std::string glossaryApplied;

	mutable std::mutex cfgMutex;
	EngineConfig config;
	std::atomic< uint64_t > cfgVersion{ 1 };
	std::atomic< bool > clearRequested{ false };
	std::atomic< bool > flushRequested{ false };

	std::thread worker;
	std::atomic< bool > quit{ false };
	std::condition_variable cv;
	std::mutex cvMutex;

	// model
	whisper_context* ctx = nullptr;
	whisper_state* state = nullptr;
	std::string loadedModelKey;
	std::string failedModelKey;
	double failedAt = 0.0;
	std::atomic< float > downloadProgress{ 0.0f };
	std::atomic< bool > idleReady{ false };

	// audio / VAD
	std::vector< float > window;      // current utterance audio (16 kHz mono)
	std::vector< float > incoming;
	double noiseFloor   = 0.005;
	bool inSpeech       = false;
	size_t voicedSamples = 0;          // voiced samples in window
	size_t silenceRun    = 0;          // trailing unvoiced samples
	size_t samplesSinceRun = 0;
	double lastRunTime     = 0.0;
	double lastInferenceSec = 0.3;
	size_t vadCarry        = 0;        // samples of `window` already analysed by VAD

	// output
	mutable std::mutex outMutex;
	std::deque< std::string > committed;
	std::string partial;
	std::string status;
	int statusKind = 0;
	double lastActivity = 0.0;
	std::string detectedLang;
	std::string uiLang = "en";
	std::atomic< uint64_t > version{ 1 };
	uint64_t committedTotal = 0;
	std::atomic< bool > modelLoaded{ false };
	std::string lastCommittedForContext;
};

}// namespace tta
