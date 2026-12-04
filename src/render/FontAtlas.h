// TextTranslateArena - signed distance field glyph atlas (stb_truetype)
// MIT License - (c) 2026 Tiago Ventura
#pragma once
#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace tta
{
struct Glyph
{
	bool valid    = false;// has a bitmap (space has none)
	float advance = 0.0f; // base px
	float x0 = 0, y0 = 0, x1 = 0, y1 = 0;// quad relative to pen, base px, y DOWN from baseline (stb convention)
	float u0 = 0, v0 = 0, u1 = 0, v1 = 0;
	int font = 0;         // 0 = primary, 1 = fallback
};

class FontAtlas
{
public:
	static constexpr int kBasePx  = 64;  // glyph rasterisation size
	static constexpr int kPad     = 12;  // SDF padding (base px)
	static constexpr int kOnEdge  = 128;
	static constexpr int kAtlas   = 2048;
	static constexpr float DistScale() { return (float)kOnEdge / (float)kPad; }// SDF units per base px

	FontAtlas();
	~FontAtlas();

	// Primary font (data is copied). Returns false if the font can't be parsed.
	bool SetFont( const unsigned char* data, size_t size );
	// Fallback font used for missing glyphs (data must stay alive - embedded).
	bool SetFallback( const unsigned char* data, size_t size );

	const Glyph& Get( char32_t cp );
	float Kern( char32_t a, char32_t b );// base px
	float Ascent() const { return ascent; }
	float Descent() const { return descent; }// negative
	float LineGap() const { return lineGap; }

	// True when the atlas overflowed while rasterising this frame; caller should call Reset() and relayout.
	bool Overflowed() const { return overflow; }
	void Reset();

	const std::vector< unsigned char >& Pixels() const { return pixels; }
	// Dirty row range since last call to ClearDirty (empty when minRow > maxRow)
	int DirtyMin() const { return dirtyMin; }
	int DirtyMax() const { return dirtyMax; }
	void ClearDirty()
	{
		dirtyMin = kAtlas;
		dirtyMax = -1;
	}
	uint64_t Generation() const { return generation; }

	struct FontData;

private:
	std::unique_ptr< FontData > primary, fallback;
	std::unordered_map< char32_t, Glyph > glyphs;
	std::vector< unsigned char > pixels;
	int penX = 1, penY = 1, rowH = 0;
	int dirtyMin = 0, dirtyMax = kAtlas - 1;
	bool overflow = false;
	float ascent = 0, descent = 0, lineGap = 0;
	uint64_t generation = 1;
	Glyph empty;
};

}// namespace tta
