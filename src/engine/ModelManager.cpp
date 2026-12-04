// TextTranslateArena - Whisper model location, download and shared cache
// MIT License - (c) 2026 Tiago Ventura
#include "ModelManager.h"
#include "whisper.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <map>
#include <mutex>
#include <thread>

#if defined( _WIN32 )
#	ifndef NOMINMAX
#		define NOMINMAX
#	endif
#	include <windows.h>
#	include <shlobj.h>
#else
#	include <dlfcn.h>
#	include <signal.h>
#	include <spawn.h>
#	include <sys/wait.h>
#	include <unistd.h>
extern char** environ;
#endif

namespace fs = std::filesystem;

namespace tta
{
const std::vector< ModelInfo >& GetModels()
{
	static const std::vector< ModelInfo > models = {
		{ "Tiny (75 MB, fastest)", "ggml-tiny.bin", 77691713ull },
		{ "Base (142 MB, fast)", "ggml-base.bin", 147951465ull },
		{ "Small (466 MB, good)", "ggml-small.bin", 487601967ull },
		{ "Large v3 Turbo Q5 (574 MB, best/fast GPU)", "ggml-large-v3-turbo-q5_0.bin", 574041195ull },
		{ "Medium (1.5 GB)", "ggml-medium.bin", 1533763059ull },
		{ "Large v3 Turbo (1.6 GB)", "ggml-large-v3-turbo.bin", 1624555275ull },
	};
	return models;
}

#if defined( _WIN32 )
static std::wstring Widen( const std::string& s )
{
	if( s.empty() )
		return std::wstring();
	int n = MultiByteToWideChar( CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0 );
	std::wstring w( n, L'\0' );
	MultiByteToWideChar( CP_UTF8, 0, s.data(), (int)s.size(), &w[ 0 ], n );
	return w;
}
static std::string Narrow( const std::wstring& w )
{
	if( w.empty() )
		return std::string();
	int n = WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr );
	std::string s( n, '\0' );
	WideCharToMultiByte( CP_UTF8, 0, w.data(), (int)w.size(), &s[ 0 ], n, nullptr, nullptr );
	return s;
}
static fs::path P( const std::string& s )
{
	return fs::path( Widen( s ) );
}
static std::string S( const fs::path& p )
{
	return Narrow( p.wstring() );
}
#else
static fs::path P( const std::string& s )
{
	return fs::path( s );
}
static std::string S( const fs::path& p )
{
	return p.string();
}
#endif

bool FileExists( const std::string& path )
{
	std::error_code ec;
	return !path.empty() && fs::is_regular_file( P( path ), ec );
}

uint64_t FileSize( const std::string& path )
{
	std::error_code ec;
	auto s = fs::file_size( P( path ), ec );
	return ec ? 0 : (uint64_t)s;
}

bool MakeDirs( const std::string& path )
{
	std::error_code ec;
	fs::create_directories( P( path ), ec );
	return fs::is_directory( P( path ), ec );
}

bool ReadFileBytes( const std::string& path, std::vector< unsigned char >& out )
{
	out.clear();
#if defined( _WIN32 )
	FILE* f = _wfopen( Widen( path ).c_str(), L"rb" );
#else
	FILE* f = fopen( path.c_str(), "rb" );
#endif
	if( !f )
		return false;
	unsigned char buf[ 65536 ];
	size_t n;
	while( ( n = fread( buf, 1, sizeof( buf ), f ) ) > 0 )
	{
		out.insert( out.end(), buf, buf + n );
		if( out.size() > 64u * 1024u * 1024u )
			break;
	}
	fclose( f );
	return !out.empty();
}

std::string ModelsFolder()
{
#if defined( _WIN32 )
	PWSTR docs = nullptr;
	fs::path base;
	if( SUCCEEDED( SHGetKnownFolderPath( FOLDERID_Documents, 0, nullptr, &docs ) ) )
		base = fs::path( docs );
	if( docs )
		CoTaskMemFree( docs );
	if( base.empty() )
	{
		wchar_t buf[ MAX_PATH ];
		DWORD n = GetEnvironmentVariableW( L"USERPROFILE", buf, MAX_PATH );
		base    = n ? fs::path( buf ) / L"Documents" : fs::path( L"C:\\" );
	}
	return S( base / L"TextTranslateArena" / L"models" );
#else
	const char* home = getenv( "HOME" );
	fs::path base    = home ? fs::path( home ) : fs::path( "/tmp" );
	return S( base / "Documents" / "TextTranslateArena" / "models" );
#endif
}

static void AnchorSymbol()
{
}

std::string PluginFolder()
{
#if defined( _WIN32 )
	HMODULE mod = nullptr;
	if( GetModuleHandleExW( GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCWSTR)&AnchorSymbol, &mod ) )
	{
		wchar_t buf[ 4096 ];
		DWORD n = GetModuleFileNameW( mod, buf, 4096 );
		if( n )
			return S( fs::path( std::wstring( buf, n ) ).parent_path() );
	}
	return std::string();
#else
	Dl_info info;
	if( dladdr( (void*)&AnchorSymbol, &info ) && info.dli_fname )
	{
		fs::path p = fs::path( info.dli_fname ).parent_path();// .../X.bundle/Contents/MacOS
#	if defined( __APPLE__ )
		if( p.filename() == "MacOS" )
		{
			fs::path res = p.parent_path() / "Resources";
			std::error_code ec;
			if( fs::is_directory( res, ec ) )
				return S( res );
		}
#	endif
		return S( p );
	}
	return std::string();
#endif
}

std::string FindModel( const std::string& fileName )
{
	std::vector< fs::path > dirs;
	std::string pf = PluginFolder();
	if( !pf.empty() )
	{
		dirs.push_back( P( pf ) / "models" );
		dirs.push_back( P( pf ) );
	}
	dirs.push_back( P( ModelsFolder() ) );
	for( auto& d : dirs )
	{
		fs::path f = d / P( fileName );
		std::error_code ec;
		if( fs::is_regular_file( f, ec ) && fs::file_size( f, ec ) > 1000000 )
			return S( f );
	}
	return std::string();
}

// ----------------------------------------------------------------------------
// Download (uses the curl binary shipped with Windows 10+/macOS)
// ----------------------------------------------------------------------------
std::string DownloadModel( const ModelInfo& m, std::atomic< float >& progress, const std::atomic< bool >& cancel, std::string& err )
{
	const std::string dir = ModelsFolder();
	if( !MakeDirs( dir ) )
	{
		err = "Cannot create " + dir;
		return std::string();
	}
	const fs::path finalPath = P( dir ) / P( m.file );
	const fs::path partPath  = P( dir ) / P( std::string( m.file ) + ".part" );
	const std::string url    = std::string( "https://huggingface.co/ggerganov/whisper.cpp/resolve/main/" ) + m.file + "?download=true";
	std::error_code ec;
	fs::remove( partPath, ec );
	progress = 0.0f;

#if defined( _WIN32 )
	std::wstring cmd = L"curl.exe -L --fail --silent --retry 3 -o \"" + partPath.wstring() + L"\" \"" + Widen( url ) + L"\"";
	STARTUPINFOW si{};
	si.cb = sizeof( si );
	PROCESS_INFORMATION pi{};
	std::vector< wchar_t > cmdBuf( cmd.begin(), cmd.end() );
	cmdBuf.push_back( 0 );
	if( !CreateProcessW( nullptr, cmdBuf.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi ) )
	{
		err = "curl.exe not found - download the model manually (see README)";
		return std::string();
	}
	DWORD exitCode = 1;
	for( ;; )
	{
		DWORD w = WaitForSingleObject( pi.hProcess, 250 );
		uint64_t sz = FileSize( S( partPath ) );
		progress    = m.approxBytes ? std::min( 0.99f, (float)sz / (float)m.approxBytes ) : 0.0f;
		if( w == WAIT_OBJECT_0 )
			break;
		if( cancel )
		{
			TerminateProcess( pi.hProcess, 1 );
			WaitForSingleObject( pi.hProcess, 2000 );
			break;
		}
	}
	GetExitCodeProcess( pi.hProcess, &exitCode );
	CloseHandle( pi.hProcess );
	CloseHandle( pi.hThread );
	const bool ok = ( exitCode == 0 ) && !cancel;
#else
	std::string part = S( partPath );
	const char* curlPath = "/usr/bin/curl";
	std::vector< std::string > args = { "curl", "-L", "--fail", "--silent", "--retry", "3", "-o", part, url };
	std::vector< char* > argv;
	for( auto& a : args )
		argv.push_back( const_cast< char* >( a.c_str() ) );
	argv.push_back( nullptr );
	pid_t pid = 0;
	if( posix_spawn( &pid, curlPath, nullptr, nullptr, argv.data(), environ ) != 0 )
	{
		err = "curl not found - download the model manually (see README)";
		return std::string();
	}
	int status = 0;
	bool done  = false;
	for( ;; )
	{
		pid_t r = waitpid( pid, &status, WNOHANG );
		uint64_t sz = FileSize( part );
		progress    = m.approxBytes ? std::min( 0.99f, (float)sz / (float)m.approxBytes ) : 0.0f;
		if( r == pid )
		{
			done = true;
			break;
		}
		if( cancel )
		{
			kill( pid, SIGTERM );
			waitpid( pid, &status, 0 );
			break;
		}
		std::this_thread::sleep_for( std::chrono::milliseconds( 250 ) );
	}
	const bool ok = done && WIFEXITED( status ) && WEXITSTATUS( status ) == 0 && !cancel;
#endif
	if( !ok || FileSize( S( partPath ) ) < 1000000 )
	{
		fs::remove( partPath, ec );
		if( !cancel )
			err = "Download failed (no internet?). Put " + std::string( m.file ) + " in " + dir;
		return std::string();
	}
	fs::remove( finalPath, ec );
	fs::rename( partPath, finalPath, ec );
	if( ec )
	{
		err = "Cannot write model file";
		return std::string();
	}
	progress = 1.0f;
	return S( finalPath );
}

// ----------------------------------------------------------------------------
// Shared contexts
// ----------------------------------------------------------------------------
namespace
{
struct CacheEntry
{
	whisper_context* ctx = nullptr;
	int refs             = 0;
};
std::mutex g_cacheMutex;
std::map< std::string, CacheEntry > g_cache;

struct FileLoader
{
	FILE* f = nullptr;
};

size_t LoaderRead( void* ctx, void* out, size_t n )
{
	return fread( out, 1, n, ( (FileLoader*)ctx )->f );
}
bool LoaderEof( void* ctx )
{
	return feof( ( (FileLoader*)ctx )->f ) != 0;
}
void LoaderClose( void* ctx )
{
	FileLoader* l = (FileLoader*)ctx;
	if( l->f )
		fclose( l->f );
	l->f = nullptr;
}
}// namespace

whisper_context* AcquireModel( const std::string& path, bool useGpu )
{
	std::lock_guard< std::mutex > lk( g_cacheMutex );
	auto it = g_cache.find( path );
	if( it != g_cache.end() && it->second.ctx )
	{
		it->second.refs++;
		return it->second.ctx;
	}
	FileLoader fl;
#if defined( _WIN32 )
	fl.f = _wfopen( Widen( path ).c_str(), L"rb" );
#else
	fl.f = fopen( path.c_str(), "rb" );
#endif
	if( !fl.f )
		return nullptr;
	whisper_model_loader loader;
	loader.context = &fl;
	loader.read    = LoaderRead;
	loader.eof     = LoaderEof;
	loader.close   = LoaderClose;

	whisper_context_params cp = whisper_context_default_params();
	cp.use_gpu                = useGpu;
	cp.flash_attn             = useGpu;
	whisper_context* ctx      = whisper_init_with_params_no_state( &loader, cp );
	if( fl.f )
		fclose( fl.f );
	if( !ctx )
		return nullptr;
	g_cache[ path ] = { ctx, 1 };
	return ctx;
}

void ReleaseModel( whisper_context* ctx )
{
	if( !ctx )
		return;
	std::lock_guard< std::mutex > lk( g_cacheMutex );
	for( auto it = g_cache.begin(); it != g_cache.end(); ++it )
	{
		if( it->second.ctx == ctx )
		{
			if( --it->second.refs <= 0 )
			{
				whisper_free( ctx );
				g_cache.erase( it );
			}
			return;
		}
	}
}

}// namespace tta
