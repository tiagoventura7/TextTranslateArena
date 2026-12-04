// TextTranslateArena - audio input capture (miniaudio)
// MIT License - (c) 2026 Tiago Ventura
#define MA_NO_DECODING
#define MA_NO_ENCODING
#define MA_NO_GENERATION
#define MA_NO_RESOURCE_MANAGER
#define MA_NO_NODE_GRAPH
#define MA_NO_ENGINE
#if defined( __APPLE__ )
#	define MA_NO_RUNTIME_LINKING
#endif
#define MINIAUDIO_IMPLEMENTATION
#include "miniaudio.h"

#include "AudioCapture.h"
#include <cmath>
#include <cstring>

namespace tta
{
namespace
{
struct GlobalAudio
{
	ma_context context;
	bool ok = false;
	std::vector< ma_device_id > captureIds;
	std::vector< AudioDeviceEntry > entries;

	GlobalAudio()
	{
		ok = ( ma_context_init( nullptr, 0, nullptr, &context ) == MA_SUCCESS );
		entries.push_back( { "Default input", 0, -1 } );
		if( ok )
		{
			ma_device_info* playback = nullptr;
			ma_device_info* capture  = nullptr;
			ma_uint32 nPlay = 0, nCap = 0;
			if( ma_context_get_devices( &context, &playback, &nPlay, &capture, &nCap ) == MA_SUCCESS )
			{
				for( ma_uint32 i = 0; i < nCap && i < 48; ++i )
				{
					captureIds.push_back( capture[ i ].id );
					AudioDeviceEntry e;
					e.name    = capture[ i ].name;
					e.kind    = 1;
					e.maIndex = (int)i;
					entries.push_back( e );
				}
			}
#if defined( _WIN32 )
			if( context.backend == ma_backend_wasapi )
				entries.push_back( { "System audio (loopback)", 2, -1 } );
#endif
		}
	}
	~GlobalAudio()
	{
		if( ok )
			ma_context_uninit( &context );
	}
};

GlobalAudio& Global()
{
	static GlobalAudio g;
	return g;
}
}// namespace

const std::vector< AudioDeviceEntry >& GetAudioDevices()
{
	return Global().entries;
}

struct AudioCapture::Impl
{
	ma_device device;
	bool initialised = false;
};

void CaptureCallback( void* pDevice, void* /*out*/, const void* in, unsigned int frames )
{
	ma_device* dev   = (ma_device*)pDevice;
	AudioCapture* me = (AudioCapture*)dev->pUserData;
	if( me && in )
		me->OnSamples( (const float*)in, frames );
}

static void DataCallbackThunk( ma_device* dev, void* out, const void* in, ma_uint32 frames )
{
	CaptureCallback( dev, out, in, frames );
}

AudioCapture::AudioCapture() :
	impl( new Impl )
{
}

AudioCapture::~AudioCapture()
{
	Stop();
}

std::string AudioCapture::LastError() const
{
	std::lock_guard< std::mutex > lk( bufMutex );
	return lastError;
}

bool AudioCapture::Start( int deviceIndex )
{
	Stop();
	GlobalAudio& g = Global();
	if( !g.ok )
	{
		std::lock_guard< std::mutex > lk( bufMutex );
		lastError = "Audio system unavailable";
		return false;
	}
	const auto& devs = g.entries;
	if( deviceIndex < 0 || deviceIndex >= (int)devs.size() )
		deviceIndex = 0;
	const AudioDeviceEntry& e = devs[ deviceIndex ];

	ma_device_config cfg = ma_device_config_init( e.kind == 2 ? ma_device_type_loopback : ma_device_type_capture );
	cfg.capture.format   = ma_format_f32;
	cfg.capture.channels = 1;
	cfg.sampleRate       = kSampleRate;
	cfg.dataCallback     = DataCallbackThunk;
	cfg.pUserData        = this;
	cfg.periodSizeInMilliseconds = 20;
	if( e.kind == 1 && e.maIndex >= 0 && e.maIndex < (int)g.captureIds.size() )
		cfg.capture.pDeviceID = &g.captureIds[ e.maIndex ];

	ma_result r = ma_device_init( &g.context, &cfg, &impl->device );
	if( r != MA_SUCCESS )
	{
		std::lock_guard< std::mutex > lk( bufMutex );
		lastError = std::string( "Audio device error: " ) + ma_result_description( r );
		return false;
	}
	impl->initialised = true;
	r                 = ma_device_start( &impl->device );
	if( r != MA_SUCCESS )
	{
		ma_device_uninit( &impl->device );
		impl->initialised = false;
		std::lock_guard< std::mutex > lk( bufMutex );
		lastError = std::string( "Audio start error: " ) + ma_result_description( r );
		return false;
	}
	{
		std::lock_guard< std::mutex > lk( bufMutex );
		lastError.clear();
	}
	currentDevice = deviceIndex;
	running       = true;
	return true;
}

void AudioCapture::Stop()
{
	if( impl && impl->initialised )
	{
		ma_device_uninit( &impl->device );
		impl->initialised = false;
	}
	running       = false;
	currentDevice = -1;
	std::lock_guard< std::mutex > lk( bufMutex );
	buffer.clear();
}

void AudioCapture::OnSamples( const float* in, unsigned int frames )
{
	const float g = gain.load();
	double sum    = 0.0;
	{
		std::lock_guard< std::mutex > lk( bufMutex );
		// keep at most 30 s queued (worker stalled / paused)
		const size_t maxSamples = (size_t)kSampleRate * 30;
		if( buffer.size() + frames > maxSamples )
		{
			size_t drop = buffer.size() + frames - maxSamples;
			drop        = std::min( drop, buffer.size() );
			buffer.erase( buffer.begin(), buffer.begin() + drop );
		}
		for( unsigned int i = 0; i < frames; ++i )
		{
			float v = in[ i ] * g;
			if( v > 1.0f )
				v = 1.0f;
			else if( v < -1.0f )
				v = -1.0f;
			buffer.push_back( v );
			sum += (double)v * v;
		}
	}
	float rms = frames ? (float)std::sqrt( sum / frames ) : 0.0f;
	float old = level.load();
	level.store( rms > old ? rms : old * 0.9f + rms * 0.1f );
}

void AudioCapture::Push( const float* samples, size_t n )
{
	OnSamples( samples, (unsigned int)n );
}

void AudioCapture::Drain( std::vector< float >& out )
{
	std::lock_guard< std::mutex > lk( bufMutex );
	out.insert( out.end(), buffer.begin(), buffer.end() );
	buffer.clear();
}

}// namespace tta
