// Feeds a WAV file through the streaming engine (simulated real time) and prints
// every live (partial) update and every committed phrase.
//   engine_test <model.bin> <audio.wav> [lang=pt] [translate=0] [speed=1.0] [glossary]
#include "SpeechEngine.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <thread>
#include <vector>

using namespace tta;

static bool ReadWav( const char* path, std::vector< float >& out )
{
	std::ifstream f( path, std::ios::binary );
	if( !f )
		return false;
	std::vector< char > d( ( std::istreambuf_iterator< char >( f ) ), std::istreambuf_iterator< char >() );
	if( d.size() < 44 || std::memcmp( d.data(), "RIFF", 4 ) || std::memcmp( d.data() + 8, "WAVE", 4 ) )
		return false;
	size_t pos = 12;
	int channels = 1, rate = 16000, bits = 16, fmt = 1;
	while( pos + 8 <= d.size() )
	{
		uint32_t sz;
		std::memcpy( &sz, d.data() + pos + 4, 4 );
		if( !std::memcmp( d.data() + pos, "fmt ", 4 ) )
		{
			uint16_t v16;
			uint32_t v32;
			std::memcpy( &v16, d.data() + pos + 8, 2 );
			fmt = v16;
			std::memcpy( &v16, d.data() + pos + 10, 2 );
			channels = v16;
			std::memcpy( &v32, d.data() + pos + 12, 4 );
			rate = (int)v32;
			std::memcpy( &v16, d.data() + pos + 22, 2 );
			bits = v16;
		}
		else if( !std::memcmp( d.data() + pos, "data", 4 ) )
		{
			size_t n = std::min< size_t >( sz, d.size() - pos - 8 );
			const char* p = d.data() + pos + 8;
			std::vector< float > mono;
			if( fmt == 1 && bits == 16 )
			{
				size_t frames = n / 2 / channels;
				for( size_t i = 0; i < frames; ++i )
				{
					float acc = 0;
					for( int c = 0; c < channels; ++c )
					{
						int16_t s;
						std::memcpy( &s, p + ( i * channels + c ) * 2, 2 );
						acc += s / 32768.0f;
					}
					mono.push_back( acc / channels );
				}
			}
			else if( fmt == 3 && bits == 32 )
			{
				size_t frames = n / 4 / channels;
				for( size_t i = 0; i < frames; ++i )
				{
					float acc = 0;
					for( int c = 0; c < channels; ++c )
					{
						float s;
						std::memcpy( &s, p + ( i * channels + c ) * 4, 4 );
						acc += s;
					}
					mono.push_back( acc / channels );
				}
			}
			else
				return false;
			// linear resample to 16 kHz
			if( rate != 16000 )
			{
				double ratio = (double)rate / 16000.0;
				size_t outN  = (size_t)( mono.size() / ratio );
				for( size_t i = 0; i < outN; ++i )
				{
					double x = i * ratio;
					size_t a = (size_t)x;
					double t = x - a;
					float va = mono[ std::min( a, mono.size() - 1 ) ], vb = mono[ std::min( a + 1, mono.size() - 1 ) ];
					out.push_back( (float)( va + ( vb - va ) * t ) );
				}
			}
			else
				out = mono;
			return true;
		}
		pos += 8 + sz + ( sz & 1 );
	}
	return false;
}

int main( int argc, char** argv )
{
	if( argc < 3 )
	{
		fprintf( stderr, "usage: %s model.bin audio.wav [lang] [translate] [speed] [glossary]\n", argv[ 0 ] );
		return 1;
	}
	std::vector< float > pcm;
	if( !ReadWav( argv[ 2 ], pcm ) )
	{
		fprintf( stderr, "cannot read wav %s\n", argv[ 2 ] );
		return 1;
	}
	EngineConfig cfg;
	cfg.model       = -1;
	cfg.customModel = argv[ 1 ];
	cfg.language    = argc > 3 ? argv[ 3 ] : "pt";
	cfg.translate   = argc > 4 && atoi( argv[ 4 ] ) != 0;
	double speed    = argc > 5 ? atof( argv[ 5 ] ) : 1.0;
	cfg.glossary    = argc > 6 ? argv[ 6 ] : "";
	cfg.device      = -1;// no audio device: we push samples ourselves
	cfg.quality     = 1;

	SpeechEngine eng;
	eng.SetConfig( cfg );
	if( !eng.WaitReady( 120 ) )
	{
		fprintf( stderr, "model not ready\n" );
		return 1;
	}
	auto s0 = eng.Snapshot();
	if( s0.statusKind == 2 )
	{
		fprintf( stderr, "engine error: %s\n", s0.status.c_str() );
		return 1;
	}
	printf( "audio: %.2f s, lang=%s translate=%d speed=%.1fx\n", pcm.size() / 16000.0, cfg.language.c_str(), (int)cfg.translate, speed );

	uint64_t lastV   = 0;
	std::string lastPartial;
	uint64_t lastTotal = 0;
	const double t0  = Now();
	const size_t chunk = 320;// 20 ms
	auto poll = [ & ]() {
		auto s = eng.Snapshot();
		if( s.version == lastV )
			return;
		lastV = s.version;
		double t = Now() - t0;
		if( s.partial != lastPartial && !s.partial.empty() )
			printf( "[%6.2f] live   : %s\n", t, s.partial.c_str() );
		lastPartial = s.partial;
		if( s.committedTotal != lastTotal )
		{
			for( uint64_t g = lastTotal; g < s.committedTotal; ++g )
			{
				size_t idx = s.committed.size() - ( s.committedTotal - g );
				printf( "[%6.2f] COMMIT : %s\n", t, s.committed[ idx ].c_str() );
			}
			lastTotal = s.committedTotal;
		}
		fflush( stdout );
	};
	for( size_t i = 0; i < pcm.size(); i += chunk )
	{
		size_t n = std::min( chunk, pcm.size() - i );
		eng.Capture().Push( pcm.data() + i, n );
		double target = ( i + n ) / 16000.0 / speed;
		while( Now() - t0 < target )
		{
			poll();
			std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
		}
	}
	// trailing silence
	std::vector< float > sil( 16000 * 2, 0.0f );
	for( size_t i = 0; i < sil.size(); i += chunk )
	{
		eng.Capture().Push( sil.data() + i, chunk );
		std::this_thread::sleep_for( std::chrono::milliseconds( (int)( 20 / speed ) ) );
		poll();
	}
	eng.Flush();
	double tEnd = Now();
	while( Now() - tEnd < 20.0 )
	{
		poll();
		if( eng.Snapshot().partial.empty() && eng.WaitReady( 0.05 ) && Now() - tEnd > 1.0 )
			break;
		std::this_thread::sleep_for( std::chrono::milliseconds( 20 ) );
	}
	poll();
	auto s = eng.Snapshot();
	std::string all;
	for( auto& c : s.committed )
		all += ( all.empty() ? "" : " " ) + c;
	printf( "\nFINAL: %s\n", all.c_str() );
	return 0;
}
