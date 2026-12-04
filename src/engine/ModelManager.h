// TextTranslateArena - Whisper model location, download and shared cache
// MIT License - (c) 2026 Tiago Ventura
#pragma once
#include <atomic>
#include <cstdint>
#include <string>
#include <vector>

struct whisper_context;

namespace tta
{
struct ModelInfo
{
	const char* label;      // shown in Resolume
	const char* file;       // ggml file name
	uint64_t approxBytes;   // for download progress
};

const std::vector< ModelInfo >& GetModels();

// Folder where models are stored / downloaded:
//   Windows: %USERPROFILE%\Documents\TextTranslateArena\models
//   macOS  : ~/Documents/TextTranslateArena/models
std::string ModelsFolder();
// Folder containing the plugin binary (dll / bundle executable).
std::string PluginFolder();

bool FileExists( const std::string& path );
uint64_t FileSize( const std::string& path );
bool MakeDirs( const std::string& path );
bool ReadFileBytes( const std::string& path, std::vector< unsigned char >& out );

// Finds an existing model file (plugin folder /models, plugin folder, models folder). Empty if not found.
std::string FindModel( const std::string& fileName );

// Downloads a model from Hugging Face (blocking; runs curl). `progress` receives 0..1.
// `cancel` aborts. Returns path on success, empty on failure (error in `err`).
std::string DownloadModel( const ModelInfo& m, std::atomic< float >& progress, const std::atomic< bool >& cancel, std::string& err );

// Shared, reference counted whisper contexts (weights are loaded once per file
// and shared by every plugin instance; each instance has its own whisper_state).
whisper_context* AcquireModel( const std::string& path, bool useGpu );
void ReleaseModel( whisper_context* ctx );

}// namespace tta
