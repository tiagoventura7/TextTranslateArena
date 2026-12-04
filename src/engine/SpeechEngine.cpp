// TextTranslateArena - real-time speech-to-text engine (whisper.cpp)
// MIT License - (c) 2026 Tiago Ventura
//
// Streaming strategy
// ------------------
//  * Audio is captured at 16 kHz mono and analysed by a light adaptive energy VAD.
//  * While someone speaks, the whole current utterance is re-decoded every `step`
//    seconds (fast greedy pass). The newest hypothesis replaces the previous one,
//    so words are corrected live as more audio (= more context) arrives.
//  * When the speaker pauses (or the utterance gets long), a final pass is run with
//    a stronger decoder (beam search + temperature fallback) using the previous
//    sentences and the user glossary as decoder prompt. That text is committed.
//  * Committed text goes through TextCorrector: hallucination filter, repetition
//    removal, glossary (exact + fuzzy) correction, overlap removal and casing.
#include "SpeechEngine.h"
#include "ModelManager.h"
#include "whisper.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>

namespace tta
{
double Now()
{
	using namespace std::chrono;
	static const auto t0 = steady_clock::now();
	return duration< double >( steady_clock::now() - t0 ).count();
}

const std::vector< LanguageInfo >& GetLanguages()
{
	static const std::vector< LanguageInfo > langs = {
		{ "pt", "Portugues", "Olá a todos, sejam bem-vindos. Vamos começar." },
		{ "en", "English", "Hello everyone, and welcome. Let's get started." },
		{ "es", "Espanol", "Hola a todos, bienvenidos. Vamos a empezar." },
		{ "fr", "Francais", "Bonjour à tous, et bienvenue. Nous allons commencer." },
		{ "de", "Deutsch", "Hallo zusammen, herzlich willkommen. Wir fangen jetzt an." },
		{ "it", "Italiano", "Ciao a tutti, benvenuti. Cominciamo." },
		{ "nl", "Nederlands", "Hallo allemaal, welkom. We gaan beginnen." },
		{ "ru", "Russian", "Здравствуйте, добро пожаловать. Давайте начнём." },
	};
	return langs;
}

static const LanguageInfo* FindLang( const std::string& code )
{
	for( auto& l : GetLanguages() )
		if( code == l.code )
			return &l;
	return nullptr;
}

static void QuietLog( enum ggml_log_level, const char*, void* )
{
}

static const size_t kSR = AudioCapture::kSampleRate;

SpeechEngine::SpeechEngine()
{
	static bool logSet = false;
	if( !logSet )
	{
		whisper_log_set( QuietLog, nullptr );
		logSet = true;
	}
	config.device = -2;// "not configured yet": capture starts on first SetConfig
	worker        = std::thread( &SpeechEngine::Run, this );
}

SpeechEngine::~SpeechEngine()
{
	quit = true;
	cv.notify_all();
	if( worker.joinable() )
		worker.join();
	capture.Stop();
	if( state )
		whisper_free_state( state );
	ReleaseModel( ctx );
}

void SpeechEngine::SetConfig( const EngineConfig& cfg )
{
	{
		std::lock_guard< std::mutex > lk( cfgMutex );
		config = cfg;
	}
	cfgVersion++;
	cv.notify_all();
}

EngineConfig SpeechEngine::GetConfig() const
{
	std::lock_guard< std::mutex > lk( cfgMutex );
	return config;
}

void SpeechEngine::Clear()
{
	clearRequested = true;
	cv.notify_all();
}

void SpeechEngine::Flush()
{
	flushRequested = true;
	cv.notify_all();
}

CaptionSnapshot SpeechEngine::Snapshot() const
{
	CaptionSnapshot s;
	std::lock_guard< std::mutex > lk( outMutex );
	s.version   = version.load();
	s.committed.assign( committed.begin(), committed.end() );
	s.committedTotal   = committedTotal;
	s.partial          = partial;
	s.lastActivity     = lastActivity;
	s.status           = status;
	s.statusKind       = statusKind;
	s.level            = capture.Level();
	s.listening        = capture.IsRunning() && modelLoaded.load();
	s.detectedLanguage = detectedLang;
	s.uiLanguage       = uiLang;
	return s;
}

bool SpeechEngine::WaitReady( double timeoutSec )
{
	double t0 = Now();
	while( Now() - t0 < timeoutSec )
	{
		if( idleReady )
			return true;
		std::this_thread::sleep_for( std::chrono::milliseconds( 20 ) );
	}
	return false;
}

std::string SpeechEngine::Tr( const char* en, const char* pt ) const
{
	return uiLang == "pt" ? pt : en;
}

void SpeechEngine::SetStatus( const std::string& s, int kind )
{
	std::lock_guard< std::mutex > lk( outMutex );
	if( status != s || statusKind != kind )
	{
		status     = s;
		statusKind = kind;
		version++;
	}
}

void SpeechEngine::SetPartial( const std::string& text )
{
	std::lock_guard< std::mutex > lk( outMutex );
	if( partial != text )
	{
		partial      = text;
		lastActivity = Now();
		version++;
	}
}

void SpeechEngine::Commit( const EngineConfig& cfg, const std::string& raw )
{
	std::string lang = cfg.translate ? "en" : ( cfg.language == "auto" ? detectedLang : cfg.language );
	std::string text = Trim( raw );
	if( !text.empty() )
	{
		text = TextCorrector::RemoveOverlap( lastCommittedForContext, text );
		text = TextCorrector::FixCase( text, TextCorrector::EndsSentence( lastCommittedForContext ), lang );
	}
	std::lock_guard< std::mutex > lk( outMutex );
	partial.clear();
	if( !text.empty() )
	{
		committed.push_back( text );
		committedTotal++;
		while( committed.size() > 24 )
			committed.pop_front();
		lastCommittedForContext = text;
	}
	lastActivity = Now();
	version++;
}

std::string SpeechEngine::BuildPrompt( const EngineConfig& cfg ) const
{
	std::string p;
	std::string lang = cfg.translate ? "en" : ( cfg.language == "auto" ? detectedLang : cfg.language );
	if( const LanguageInfo* li = FindLang( lang ) )
		p = li->prompt;
	std::string g = corrector.GlossaryPrompt();
	if( !g.empty() )
		p += " " + g;
	if( cfg.context )
	{
		// last ~40 words of committed text
		std::string ctxText;
		{
			std::lock_guard< std::mutex > lk( outMutex );
			for( auto& c : committed )
				ctxText += ( ctxText.empty() ? "" : " " ) + c;
		}
		std::vector< std::string > w = SplitWords( ctxText );
		size_t from = w.size() > 40 ? w.size() - 40 : 0;
		std::string tail = JoinWords( w, from );
		if( !tail.empty() )
			p += " " + tail;
	}
	return p;
}

// ----------------------------------------------------------------------------
// Model / capture management
// ----------------------------------------------------------------------------
bool SpeechEngine::EnsureModel( const EngineConfig& cfg )
{
	const auto& models = GetModels();
	std::string key;
	const ModelInfo* mi = nullptr;
	if( cfg.model < 0 )
		key = "file:" + cfg.customModel;
	else
	{
		mi  = &models[ std::min( (size_t)cfg.model, models.size() - 1 ) ];
		key = mi->file;
	}
	if( key == loadedModelKey && ctx && state )
		return true;
	if( key == failedModelKey && Now() - failedAt < 60.0 )
		return false;

	// release current
	if( state )
	{
		whisper_free_state( state );
		state = nullptr;
	}
	ReleaseModel( ctx );
	ctx = nullptr;
	loadedModelKey.clear();
	modelLoaded = false;
	idleReady   = false;

	std::string path;
	if( cfg.model < 0 )
	{
		path = cfg.customModel;
		if( !FileExists( path ) )
		{
			SetStatus( Tr( "Select a Whisper model file (.bin)", "Escolhe um ficheiro de modelo Whisper (.bin)" ), 2 );
			failedModelKey = key;
			failedAt       = Now();
			idleReady      = true;
			return false;
		}
	}
	else
	{
		path = FindModel( mi->file );
		if( path.empty() )
		{
			std::string err;
			std::atomic< bool > cancel{ false };
			// Download on a helper thread so that we can keep reporting progress and react to config changes.
			std::string result;
			bool finished = false;
			std::thread dl( [ & ]() {
				result   = DownloadModel( *mi, downloadProgress, cancel, err );
				finished = true;
			} );
			const uint64_t startCfg = cfgVersion.load();
			while( !finished )
			{
				char buf[ 160 ];
				snprintf( buf, sizeof( buf ), "%s %s... %d%%", Tr( "Downloading model", "A transferir modelo" ).c_str(), mi->file, (int)( downloadProgress.load() * 100.0f ) );
				SetStatus( buf, 1 );
				if( quit )
					cancel = true;
				else if( cfgVersion.load() != startCfg )
				{
					EngineConfig now = GetConfig();
					if( now.model != cfg.model )
						cancel = true;
				}
				std::this_thread::sleep_for( std::chrono::milliseconds( 200 ) );
			}
			dl.join();
			if( result.empty() )
			{
				if( !cancel )
				{
					SetStatus( err, 2 );
					failedModelKey = key;
					failedAt       = Now();
				}
				idleReady = true;
				return false;
			}
			path = result;
		}
	}

	SetStatus( Tr( "Loading model...", "A carregar modelo..." ), 1 );
	ctx = AcquireModel( path, true );
	if( ctx )
		state = whisper_init_state( ctx );
	if( !ctx || !state )
	{
		if( state )
			whisper_free_state( state ), state = nullptr;
		ReleaseModel( ctx );
		ctx = nullptr;
		SetStatus( Tr( "Could not load model ", "Erro ao carregar modelo " ) + path, 2 );
		failedModelKey = key;
		failedAt       = Now();
		idleReady      = true;
		return false;
	}
	loadedModelKey = key;
	modelLoaded    = true;
	failedModelKey.clear();
	SetStatus( "", 0 );
	return true;
}

void SpeechEngine::EnsureCapture( const EngineConfig& cfg )
{
	if( cfg.device < 0 )
	{
		if( capture.IsRunning() )
			capture.Stop();
		return;
	}
	if( !capture.IsRunning() || capture.CurrentDevice() != cfg.device )
	{
		if( !capture.Start( cfg.device ) )
			SetStatus( capture.LastError(), 2 );
	}
	capture.SetGain( cfg.gain );
}

// ----------------------------------------------------------------------------
// Whisper call
// ----------------------------------------------------------------------------
struct AbortCtx
{
	std::atomic< bool >* quit;
	std::atomic< bool >* clear;
};
static bool AbortCb( void* ud )
{
	AbortCtx* a = (AbortCtx*)ud;
	return a->quit->load() || a->clear->load();
}

bool SpeechEngine::Transcribe( const EngineConfig& cfg, const std::vector< float >& pcmIn, bool final, std::vector< Segment >& out )
{
	out.clear();
	if( !ctx || !state )
		return false;

	std::vector< float > pcm = pcmIn;
	// whisper needs >= 1 s; pad with silence
	const size_t minLen = kSR + kSR / 10;
	if( pcm.size() < minLen )
		pcm.resize( minLen, 0.0f );

	const bool beam               = final && cfg.quality >= 1;
	whisper_full_params p         = whisper_full_default_params( beam ? WHISPER_SAMPLING_BEAM_SEARCH : WHISPER_SAMPLING_GREEDY );
	int hw                        = (int)std::thread::hardware_concurrency();
	p.n_threads                   = cfg.threads > 0 ? cfg.threads : std::max( 2, std::min( 8, hw > 2 ? hw - 2 : 2 ) );
	p.print_progress              = false;
	p.print_realtime              = false;
	p.print_special               = false;
	p.print_timestamps            = false;
	p.translate                   = cfg.translate;
	p.no_context                  = true;
	p.single_segment              = false;
	p.no_timestamps               = false;
	p.suppress_blank              = true;
	p.suppress_nst                = true;
	p.temperature                 = 0.0f;
	p.temperature_inc             = ( final && cfg.quality >= 1 ) ? 0.2f : 0.0f;
	p.no_speech_thold             = 0.6f;
	p.beam_search.beam_size       = cfg.quality >= 2 ? 5 : 3;
	p.greedy.best_of              = 1;
	std::string lang              = cfg.language.empty() ? "auto" : cfg.language;
	p.language                    = lang.c_str();
	p.detect_language             = false;
	std::string prompt            = BuildPrompt( cfg );
	p.initial_prompt              = prompt.empty() ? nullptr : prompt.c_str();
	// Speed up partial passes on short windows by shrinking the encoder context.
	if( !final && cfg.quality == 0 )
	{
		int ctxFrames = (int)( pcm.size() * 50 / kSR ) + 128;// 50 frames per second + margin
		p.audio_ctx   = std::min( 1500, ctxFrames );
	}
	AbortCtx ac{ &quit, &clearRequested };
	p.abort_callback           = AbortCb;
	p.abort_callback_user_data = &ac;

	double t0 = Now();
	int rc    = whisper_full_with_state( ctx, state, p, pcm.data(), (int)pcm.size() );
	lastInferenceSec = Now() - t0;
	if( rc != 0 )
		return false;

	if( lang == "auto" )
	{
		int id = whisper_full_lang_id_from_state( state );
		if( id >= 0 )
		{
			std::lock_guard< std::mutex > lk( outMutex );
			detectedLang = whisper_lang_str( id );
		}
	}

	const LanguageInfo* li = FindLang( cfg.translate ? "en" : ( lang == "auto" ? detectedLang : lang ) );
	std::string promptLow  = li ? ToLowerUtf8( li->prompt ) : std::string();

	const int n = whisper_full_n_segments_from_state( state );
	for( int i = 0; i < n; ++i )
	{
		Segment s;
		s.text     = whisper_full_get_segment_text_from_state( state, i );
		s.t0       = whisper_full_get_segment_t0_from_state( state, i );
		s.t1       = whisper_full_get_segment_t1_from_state( state, i );
		s.noSpeech = whisper_full_get_segment_no_speech_prob_from_state( state, i );
		// segments beyond the real audio (padding) are noise
		if( s.t0 * kSR / 100 >= (int64_t)pcmIn.size() + (int64_t)kSR / 5 )
			continue;
		std::string cleaned = corrector.CleanSegment( s.text, cfg.translate ? "en" : lang );
		if( cleaned.empty() )
			continue;
		// prompt echo
		std::string low = ToLowerUtf8( cleaned );
		if( !promptLow.empty() && low.size() > 8 && promptLow.find( low ) != std::string::npos )
			continue;
		if( s.noSpeech > 0.8f && cleaned.size() < 12 )
			continue;
		s.text = cleaned;
		out.push_back( s );
	}
	return true;
}

// ----------------------------------------------------------------------------
// Main loop
// ----------------------------------------------------------------------------
void SpeechEngine::Run()
{
	uint64_t seenCfg = 0;
	EngineConfig cfg;
	while( !quit )
	{
		if( cfgVersion.load() != seenCfg )
		{
			seenCfg = cfgVersion.load();
			cfg     = GetConfig();
			{
				std::lock_guard< std::mutex > lk( outMutex );
				std::string ui = cfg.language == "auto" ? ( detectedLang.empty() ? "en" : detectedLang ) : cfg.language;
				uiLang         = ui == "pt" ? "pt" : "en";
			}
			if( cfg.glossary != glossaryApplied )
			{
				corrector.SetGlossary( cfg.glossary );
				glossaryApplied = cfg.glossary;
			}
		}
		if( cfg.device == -2 )
		{
			std::unique_lock< std::mutex > lk( cvMutex );
			cv.wait_for( lk, std::chrono::milliseconds( 50 ) );
			continue;
		}

		if( clearRequested )
		{
			clearRequested = false;
			window.clear();
			incoming.clear();
			inSpeech      = false;
			voicedSamples = silenceRun = samplesSinceRun = vadCarry = 0;
			std::lock_guard< std::mutex > lk( outMutex );
			committed.clear();
			partial.clear();
			lastCommittedForContext.clear();
			lastActivity = Now();
			version++;
		}

		if( !EnsureModel( cfg ) )
		{
			std::unique_lock< std::mutex > lk( cvMutex );
			cv.wait_for( lk, std::chrono::milliseconds( 250 ) );
			continue;
		}
		EnsureCapture( cfg );

		if( cfg.paused )
		{
			std::vector< float > discard;
			capture.Drain( discard );
			window.clear();
			inSpeech = false;
			voicedSamples = silenceRun = samplesSinceRun = vadCarry = 0;
			SetPartial( "" );
			SetStatus( Tr( "Paused", "Em pausa" ), 0 );
			idleReady = true;
			std::unique_lock< std::mutex > lk( cvMutex );
			cv.wait_for( lk, std::chrono::milliseconds( 100 ) );
			continue;
		}
		else
		{
			std::lock_guard< std::mutex > lk( outMutex );
			if( statusKind == 0 && !status.empty() )
			{
				status.clear();
				version++;
			}
		}

		ProcessAudio( cfg );
		{
			std::unique_lock< std::mutex > lk( cvMutex );
			cv.wait_for( lk, std::chrono::milliseconds( 30 ) );
		}
	}
}

void SpeechEngine::ProcessAudio( const EngineConfig& cfg )
{
	incoming.clear();
	capture.Drain( incoming );
	const bool flush = flushRequested.exchange( false );

	if( !incoming.empty() )
	{
		window.insert( window.end(), incoming.begin(), incoming.end() );
		samplesSinceRun += incoming.size();
	}

	// ---- VAD on 20 ms frames ------------------------------------------------
	const size_t frame = kSR / 50;
	const float s      = std::min( 1.0f, std::max( 0.0f, cfg.sensitivity ) );
	const double minThr = 0.025 * std::pow( 0.08, s );// s=0 -> 0.025, s=1 -> 0.002
	const double k      = 4.0 - 2.2 * s;
	while( vadCarry + frame <= window.size() )
	{
		double sum = 0.0;
		for( size_t i = 0; i < frame; ++i )
		{
			double v = window[ vadCarry + i ];
			sum += v * v;
		}
		double rms = std::sqrt( sum / frame );
		if( rms < noiseFloor )
			noiseFloor = noiseFloor * 0.9 + rms * 0.1;
		else
			noiseFloor = std::min( 0.05, noiseFloor * 1.0015 + 1e-6 );
		double thr  = std::max( minThr, noiseFloor * k );
		bool voiced = rms > thr;
		if( voiced )
		{
			voicedSamples += frame;
			silenceRun = 0;
			inSpeech   = true;
		}
		else
			silenceRun += frame;
		vadCarry += frame;
	}

	const size_t preroll = kSR * 4 / 10;
	if( !inSpeech )
	{
		// keep a short pre-roll only
		if( window.size() > preroll )
		{
			size_t drop = window.size() - preroll;
			window.erase( window.begin(), window.begin() + drop );
			vadCarry = vadCarry > drop ? vadCarry - drop : 0;
		}
		samplesSinceRun = 0;
		voicedSamples   = 0;
		idleReady       = true;
		if( flush )
			SetPartial( "" );
		return;
	}
	idleReady = false;

	const double endSilenceSec = 0.55 + 0.25 * ( 1.0 - s ) + std::min( 0.4, lastInferenceSec * 0.5 );
	const double maxWindowSec  = cfg.quality == 0 ? 8.0 : ( cfg.quality == 1 ? 12.0 : 15.0 );
	const double winSec        = (double)window.size() / kSR;
	const bool endOfUtterance  = flush || (double)silenceRun / kSR >= endSilenceSec;
	const bool tooLong         = winSec >= maxWindowSec;

	std::vector< Segment > segs;
	if( endOfUtterance )
	{
		if( voicedSamples >= kSR / 5 )// at least 200 ms of voice
		{
			// trim trailing silence but keep 300 ms
			std::vector< float > pcm = window;
			size_t keepTail          = kSR * 3 / 10;
			if( silenceRun > keepTail )
				pcm.resize( pcm.size() - std::min( pcm.size(), silenceRun - keepTail ) );
			if( Transcribe( cfg, pcm, true, segs ) )
			{
				std::string text;
				for( auto& sg : segs )
					text += ( text.empty() ? "" : " " ) + sg.text;
				Commit( cfg, text );
			}
		}
		else
			SetPartial( "" );
		// reset utterance, keep a little tail as pre-roll for the next one
		if( window.size() > preroll )
			window.erase( window.begin(), window.end() - preroll );
		vadCarry        = window.size();
		inSpeech        = false;
		voicedSamples   = 0;
		silenceRun      = 0;
		samplesSinceRun = 0;
		lastRunTime     = Now();
		return;
	}

	if( tooLong )
	{
		if( Transcribe( cfg, window, true, segs ) && !segs.empty() )
		{
			size_t cutSample = window.size() - std::min( window.size(), (size_t)( kSR * 3 / 10 ) );
			std::string text;
			std::string rest;
			if( segs.size() >= 2 )
			{
				// commit all but the last segment, keep its audio for the next window
				for( size_t i = 0; i + 1 < segs.size(); ++i )
					text += ( text.empty() ? "" : " " ) + segs[ i ].text;
				cutSample = (size_t)std::max< int64_t >( 0, segs.back().t0 ) * kSR / 100;
				cutSample = std::min( cutSample, window.size() );
				rest      = segs.back().text;
			}
			else
				text = segs[ 0 ].text;
			Commit( cfg, text );
			if( !rest.empty() )
				SetPartial( rest );
			window.erase( window.begin(), window.begin() + cutSample );
		}
		else
		{
			// nothing recognised in a long window: drop most of it
			window.erase( window.begin(), window.end() - std::min( window.size(), (size_t)kSR ) );
		}
		vadCarry        = window.size();
		voicedSamples   = window.size();
		samplesSinceRun = 0;
		lastRunTime     = Now();
		return;
	}

	// ---- live partial --------------------------------------------------------
	const double step = std::max( (double)cfg.stepSec, lastInferenceSec * 1.1 );
	if( winSec >= 0.8 && samplesSinceRun >= kSR / 10 && Now() - lastRunTime >= step )
	{
		if( Transcribe( cfg, window, false, segs ) )
		{
			std::string text;
			for( auto& sg : segs )
				text += ( text.empty() ? "" : " " ) + sg.text;
			std::string prev;
			{
				std::lock_guard< std::mutex > lk( outMutex );
				prev = lastCommittedForContext;
			}
			std::string lang = cfg.translate ? "en" : ( cfg.language == "auto" ? detectedLang : cfg.language );
			text = TextCorrector::RemoveOverlap( prev, text );
			text = TextCorrector::FixCase( text, TextCorrector::EndsSentence( prev ), lang );
			SetPartial( text );
		}
		samplesSinceRun = 0;
		lastRunTime     = Now();
	}
}

}// namespace tta
