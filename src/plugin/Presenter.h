// TextTranslateArena - turns engine snapshots into rendered captions
// MIT License - (c) 2026 Tiago Ventura
#pragma once
#include "../engine/SpeechEngine.h"
#include "../render/CaptionLayout.h"
#include "../render/FontAtlas.h"
#include "../render/TextRenderer.h"
#include <string>
#include <vector>

namespace tta
{
struct StylePreset
{
	const char* name;
	float fill[ 3 ];
	float effect[ 3 ];
	float outline;   // 0..1 slider
	float shadow;    // 0..1 slider
	float box;       // 0..1 slider
	ShadowKind shadowKind;
	BoxMode boxMode;
	float radiusEm;  // box corner radius in em
	bool karaoke;
};
const std::vector< StylePreset >& GetStyles();

struct FontChoice
{
	const char* name;
	int embeddedIndex;// -1 = custom file
};
const std::vector< FontChoice >& GetFonts();

// All visual settings (normalised the same way as the Resolume parameters).
struct VisualSettings
{
	float posX = 0.5f, posY = 0.08f;
	float width = 0.8f;      // 0.1..1 of viewport
	float size  = 0.25f;     // 0..1 -> text height 2%..20% of viewport height
	int maxLines = 2;
	float lineSpacing = 1.1f;
	Align align = Align::Center;
	VAnchor vanchor = VAnchor::Bottom;
	int mode = 0;            // 0 roll-up, 1 phrase (pop-on)
	float holdSec = 6.0f;    // < 0 = forever
	float fadeSec = 0.5f;
	int style = 0;
	int font  = 1;
	std::string fontFile;
	float fill[ 4 ]   = { 1, 1, 1, 1 };
	float effect[ 3 ] = { 0, 0, 0 };
	float outline = 0.35f;   // 0..1
	float shadow  = 0.0f;    // 0..1
	float box     = 0.0f;    // 0..1
	bool uppercase = false;
	bool showPartial = true;
	bool animate = true;
	bool showStatus = true;
	bool preview = false;
};

class Presenter
{
public:
	Presenter();
	bool InitGL();
	void ReleaseGL();

	// Updates the displayed words from an engine snapshot (cheap if version unchanged).
	void Update( const CaptionSnapshot& snap, const VisualSettings& vs, double now );
	void Clear();
	// Renders into the currently bound framebuffer of size w x h.
	void Render( const VisualSettings& vs, float w, float h, double now );

	const std::vector< DisplayWord >& Words() const { return words; }

private:
	void EnsureFont( const VisualSettings& vs );
	void BuildStyle( const VisualSettings& vs, float textPx, RenderStyle& rs, LayoutSettings& ls ) const;

	FontAtlas atlas;
	FontAtlas statusAtlas;
	TextRenderer renderer;
	bool glReady = false;
	int loadedFont = -2;
	std::string loadedFontFile;

	std::vector< DisplayWord > words;
	std::vector< int64_t > wordPhrase;// phrase id (or -1 = partial) per word
	std::vector< int > wordIndexInPhrase;
	uint64_t lastVersion = 0;
	uint64_t paragraphStart = 0;
	double lastActivity = -1e9;
	std::string status;
	int statusKind = 0;
	std::string uiLang = "en";
	int lastMode = -1;
	bool lastShowPartial = true;
	CaptionSnapshot lastSnap;
};

}// namespace tta
