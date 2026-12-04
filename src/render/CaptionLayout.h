// TextTranslateArena - caption layout (word wrap, alignment, per-word animation)
// MIT License - (c) 2026 Tiago Ventura
#pragma once
#include "FontAtlas.h"
#include <string>
#include <vector>

namespace tta
{
struct DisplayWord
{
	std::string text;
	double birth  = 0.0;  // when the word appeared / changed (seconds)
	bool partial  = false;// still being revised
};

struct GlyphQuad
{
	float x0, y0, x1, y1;// pixels, y up
	float u0, v0, u1, v1;
	float r, g, b, a;    // fill colour, a = word alpha
	float hl;            // highlight amount 0..1
};

struct BoxQuad
{
	float x0, y0, x1, y1;// pixels, y up
};

enum class Align
{
	Left,
	Center,
	Right
};
enum class VAnchor
{
	Bottom,
	Middle,
	Top
};
enum class BoxMode
{
	None,
	PerLine,
	Block
};

struct LayoutSettings
{
	float viewportW = 1920, viewportH = 1080;
	float posX = 0.5f, posY = 0.1f;// anchor point (0..1, y up)
	float boxWidth   = 0.8f;       // fraction of viewport width used for wrapping
	float textPx     = 64.0f;      // cap/em size in pixels
	int maxLines     = 2;
	float lineSpacing = 1.0f;
	Align align       = Align::Center;
	VAnchor vanchor   = VAnchor::Bottom;
	bool uppercase    = false;
	bool animate      = true;  // fade new / corrected words in
	bool karaoke      = false; // highlight new words
	float partialAlpha = 0.8f; // alpha multiplier for words still being revised
	float fill[ 3 ]    = { 1, 1, 1 };
	BoxMode boxMode    = BoxMode::None;
	float boxPadX = 0.35f, boxPadY = 0.12f;// in em
	double now         = 0.0;
};

struct LayoutResult
{
	std::vector< GlyphQuad > glyphs;
	std::vector< BoxQuad > boxes;
	float scale = 1.0f;// screen px per base px
	int lines   = 0;
};

// Lays out words; returns false if the atlas overflowed (call atlas.Reset() and retry).
bool LayoutCaption( FontAtlas& atlas, const std::vector< DisplayWord >& words, const LayoutSettings& s, LayoutResult& out );

}// namespace tta
