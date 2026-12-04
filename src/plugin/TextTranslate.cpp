// TextTranslateArena - FFGL source plugin for Resolume Arena / Avenue
// Live speech-to-text subtitles: 8 languages, translation to English, positionable,
// resizable and styled captions with context-aware real-time correction.
// MIT License - (c) 2026 Tiago Ventura
#include "TextTranslate.h"
#include "../engine/ModelManager.h"
#include <algorithm>
#include <cmath>

using namespace tta;

#ifndef TTA_VERSION_MAJOR
#	define TTA_VERSION_MAJOR 1
#	define TTA_VERSION_MINOR 0
#endif

static CFFGLPluginInfo PluginInfo(
	PluginFactory< TextTranslate >,
	"TTAr",                    // unique ID
	"TextTranslate",           // name (max 16 chars)
	2,                         // API major
	1,                         // API minor
	TTA_VERSION_MAJOR,         // plugin major
	TTA_VERSION_MINOR,         // plugin minor
	FF_SOURCE,
	"Live speech-to-text subtitles (Whisper) - 8 languages, styles, real-time contextual correction",
	"TextTranslateArena by Tiago Ventura - github.com/tiagoventura7/TextTranslateArena" );

enum Param : unsigned int
{
	// Speech
	P_LANGUAGE,
	P_OUTPUT,
	P_MODEL,
	P_MODEL_FILE,
	P_INPUT,
	P_GAIN,
	P_SENSITIVITY,
	P_REFRESH,
	P_QUALITY,
	P_CONTEXT,
	P_GLOSSARY,
	P_PAUSE,
	P_CLEAR,
	// Layout
	P_POSX,
	P_POSY,
	P_WIDTH,
	P_SIZE,
	P_MAXLINES,
	P_ALIGN,
	P_ANCHOR,
	P_LINESPACING,
	P_MODE,
	P_HOLD,
	P_FADE,
	// Style
	P_STYLE,
	P_FONT,
	P_FONT_FILE,
	P_FILL_R,
	P_FILL_G,
	P_FILL_B,
	P_FILL_A,
	P_FX_R,
	P_FX_G,
	P_FX_B,
	P_OUTLINE,
	P_SHADOW,
	P_BOX,
	P_UPPERCASE,
	P_SHOW_LIVE,
	P_ANIMATE,
	P_STATUS,
	P_PREVIEW,
	P_COUNT
};

static int OptIndex( float v, int count )
{
	return std::max( 0, std::min( count - 1, (int)std::lround( v ) ) );
}

TextTranslate::TextTranslate()
{
	SetMinInputs( 0 );
	SetMaxInputs( 0 );

	auto SetOption = [ this ]( TextTranslate*, unsigned int idx, const char* name, const std::vector< std::string >& elems, int def ) {
		SetOptionParamInfo( idx, name, (unsigned int)elems.size(), (float)def );
		for( size_t i = 0; i < elems.size(); ++i )
			SetParamElementInfo( idx, (unsigned int)i, elems[ i ].c_str(), (float)i );
	};

	// ---------------- Speech ----------------
	{
		std::vector< std::string > langs = { "Auto detect" };
		const char* labels[]             = { "Portugues (PT)", "English (EN)", "Espanol (ES)", "Francais (FR)", "Deutsch (DE)", "Italiano (IT)", "Nederlands (NL)", "Russian (RU)" };
		for( auto* l : labels )
			langs.push_back( l );
		SetOption( this, P_LANGUAGE, "Language", langs, 1 );
		values[ P_LANGUAGE ] = 1;
	}
	SetOption( this, P_OUTPUT, "Output", { "Same language", "Translate to English" }, 0 );
	{
		std::vector< std::string > models;
		for( auto& m : GetModels() )
			models.push_back( m.label );
		models.push_back( "Custom model file" );
		SetOption( this, P_MODEL, "Model", models, 1 );
		values[ P_MODEL ] = 1;
	}
	SetFileParamInfo( P_MODEL_FILE, "Model file", { "bin" }, "" );
	{
		std::vector< std::string > inputs;
		for( auto& d : GetAudioDevices() )
			inputs.push_back( d.name );
		SetOption( this, P_INPUT, "Audio input", inputs, 0 );
	}
	values[ P_GAIN ]        = 0.25f;// x1
	values[ P_SENSITIVITY ] = 0.5f;
	values[ P_REFRESH ]     = 0.18f;// ~0.6 s
	SetParamInfo( P_GAIN, "Input gain", FF_TYPE_STANDARD, values[ P_GAIN ] );
	SetParamInfo( P_SENSITIVITY, "Sensitivity", FF_TYPE_STANDARD, values[ P_SENSITIVITY ] );
	SetParamInfo( P_REFRESH, "Live refresh", FF_TYPE_STANDARD, values[ P_REFRESH ] );
	SetOption( this, P_QUALITY, "Quality", { "Fast", "Balanced", "Accurate" }, 1 );
	values[ P_QUALITY ] = 1;
	SetParamInfo( P_CONTEXT, "Context correct", FF_TYPE_BOOLEAN, true );
	values[ P_CONTEXT ] = 1;
	SetParamInfo( P_GLOSSARY, "Glossary", FF_TYPE_TEXT, "" );
	SetParamInfo( P_PAUSE, "Pause", FF_TYPE_BOOLEAN, false );
	SetParamInfo( P_CLEAR, "Clear", FF_TYPE_EVENT, false );

	// ---------------- Layout ----------------
	values[ P_POSX ]        = 0.5f;
	values[ P_POSY ]        = 0.08f;
	values[ P_WIDTH ]       = 0.78f;// 0.8 of width
	values[ P_SIZE ]        = 0.25f;
	values[ P_LINESPACING ] = 0.25f;
	values[ P_HOLD ]        = 0.2f;// 6 s
	values[ P_FADE ]        = 0.17f;
	SetParamInfo( P_POSX, "Position X", FF_TYPE_XPOS, values[ P_POSX ] );
	SetParamInfo( P_POSY, "Position Y", FF_TYPE_YPOS, values[ P_POSY ] );
	SetParamInfo( P_WIDTH, "Width", FF_TYPE_STANDARD, values[ P_WIDTH ] );
	SetParamInfo( P_SIZE, "Text size", FF_TYPE_STANDARD, values[ P_SIZE ] );
	SetOption( this, P_MAXLINES, "Max lines", { "1", "2", "3", "4", "5", "6" }, 1 );
	values[ P_MAXLINES ] = 1;
	SetOption( this, P_ALIGN, "Align", { "Left", "Center", "Right" }, 1 );
	values[ P_ALIGN ] = 1;
	SetOption( this, P_ANCHOR, "Anchor", { "Bottom (grow up)", "Middle", "Top (grow down)" }, 0 );
	SetParamInfo( P_LINESPACING, "Line spacing", FF_TYPE_STANDARD, values[ P_LINESPACING ] );
	SetOption( this, P_MODE, "Display mode", { "Roll-up (continuous)", "Phrase (pop-on)" }, 0 );
	SetParamInfo( P_HOLD, "Hold time", FF_TYPE_STANDARD, values[ P_HOLD ] );
	SetParamInfo( P_FADE, "Fade time", FF_TYPE_STANDARD, values[ P_FADE ] );

	// ---------------- Style ----------------
	{
		std::vector< std::string > styles;
		for( auto& s : GetStyles() )
			styles.push_back( s.name );
		SetOption( this, P_STYLE, "Style", styles, 0 );
		std::vector< std::string > fonts;
		for( auto& f : GetFonts() )
			fonts.push_back( f.name );
		SetOption( this, P_FONT, "Font", fonts, 1 );
		values[ P_FONT ] = 1;
	}
	SetFileParamInfo( P_FONT_FILE, "Font file", { "ttf", "otf", "ttc" }, "" );
	ApplyStylePreset( 0, false );
	SetParamInfo( P_FILL_R, "Text red", FF_TYPE_RED, values[ P_FILL_R ] );
	SetParamInfo( P_FILL_G, "Text green", FF_TYPE_GREEN, values[ P_FILL_G ] );
	SetParamInfo( P_FILL_B, "Text blue", FF_TYPE_BLUE, values[ P_FILL_B ] );
	SetParamInfo( P_FILL_A, "Text alpha", FF_TYPE_ALPHA, values[ P_FILL_A ] );
	SetParamInfo( P_FX_R, "Effect red", FF_TYPE_RED, values[ P_FX_R ] );
	SetParamInfo( P_FX_G, "Effect green", FF_TYPE_GREEN, values[ P_FX_G ] );
	SetParamInfo( P_FX_B, "Effect blue", FF_TYPE_BLUE, values[ P_FX_B ] );
	SetParamInfo( P_OUTLINE, "Outline", FF_TYPE_STANDARD, values[ P_OUTLINE ] );
	SetParamInfo( P_SHADOW, "Shadow / Glow", FF_TYPE_STANDARD, values[ P_SHADOW ] );
	SetParamInfo( P_BOX, "Box opacity", FF_TYPE_STANDARD, values[ P_BOX ] );
	SetParamInfo( P_UPPERCASE, "Uppercase", FF_TYPE_BOOLEAN, false );
	SetParamInfo( P_SHOW_LIVE, "Show live text", FF_TYPE_BOOLEAN, true );
	values[ P_SHOW_LIVE ] = 1;
	SetParamInfo( P_ANIMATE, "Animate words", FF_TYPE_BOOLEAN, true );
	values[ P_ANIMATE ] = 1;
	SetParamInfo( P_STATUS, "Show status", FF_TYPE_BOOLEAN, true );
	values[ P_STATUS ] = 1;
	SetParamInfo( P_PREVIEW, "Preview text", FF_TYPE_BOOLEAN, false );

	for( unsigned int i = P_LANGUAGE; i <= P_CLEAR; ++i )
		SetParamGroup( i, "Speech" );
	for( unsigned int i = P_POSX; i <= P_FADE; ++i )
		SetParamGroup( i, "Layout" );
	for( unsigned int i = P_STYLE; i < P_COUNT; ++i )
		SetParamGroup( i, "Style" );

	engine.reset( new SpeechEngine() );
}

TextTranslate::~TextTranslate()
{
	engine.reset();
}

void TextTranslate::ApplyStylePreset( int style, bool raiseEvents )
{
	const auto& styles = GetStyles();
	style              = std::max( 0, std::min( style, (int)styles.size() - 1 ) );
	const StylePreset& p = styles[ style ];
	values[ P_FILL_R ]   = p.fill[ 0 ];
	values[ P_FILL_G ]   = p.fill[ 1 ];
	values[ P_FILL_B ]   = p.fill[ 2 ];
	values[ P_FILL_A ]   = 1.0f;
	values[ P_FX_R ]     = p.effect[ 0 ];
	values[ P_FX_G ]     = p.effect[ 1 ];
	values[ P_FX_B ]     = p.effect[ 2 ];
	values[ P_OUTLINE ]  = p.outline;
	values[ P_SHADOW ]   = p.shadow;
	values[ P_BOX ]      = p.box;
	currentStyle         = style;
	values[ P_STYLE ]    = (float)style;
	if( raiseEvents )
	{
		for( unsigned int i : { P_FILL_R, P_FILL_G, P_FILL_B, P_FILL_A, P_FX_R, P_FX_G, P_FX_B, P_OUTLINE, P_SHADOW, P_BOX } )
			RaiseParamEvent( i, FF_EVENT_FLAG_VALUE );
	}
}

EngineConfig TextTranslate::BuildEngineConfig() const
{
	EngineConfig c;
	const auto& langs = GetLanguages();
	int li            = OptIndex( values[ P_LANGUAGE ], (int)langs.size() + 1 );
	c.language        = li == 0 ? "auto" : langs[ li - 1 ].code;
	c.translate       = OptIndex( values[ P_OUTPUT ], 2 ) == 1;
	int mi            = OptIndex( values[ P_MODEL ], (int)GetModels().size() + 1 );
	c.model           = mi >= (int)GetModels().size() ? -1 : mi;
	c.customModel     = modelFile;
	c.device          = OptIndex( values[ P_INPUT ], (int)GetAudioDevices().size() );
	c.gain            = values[ P_GAIN ] * 4.0f;
	c.sensitivity     = values[ P_SENSITIVITY ];
	c.stepSec         = 0.3f + values[ P_REFRESH ] * 1.7f;
	c.quality         = OptIndex( values[ P_QUALITY ], 3 );
	c.context         = values[ P_CONTEXT ] > 0.5f;
	c.glossary        = glossary;
	c.paused          = values[ P_PAUSE ] > 0.5f;
	return c;
}

FFResult TextTranslate::InitGL( const FFGLViewportStruct* vp )
{
	if( !presenter.InitGL() )
	{
		FFGLLog::LogToHost( "TextTranslate: failed to compile shaders" );
		return FF_FAIL;
	}
	return CFFGLPlugin::InitGL( vp );
}

FFResult TextTranslate::DeInitGL()
{
	presenter.ReleaseGL();
	return FF_SUCCESS;
}

FFResult TextTranslate::ProcessOpenGL( ProcessOpenGLStruct* )
{
	const double now = Now();
	if( engineDirty )
	{
		engine->SetConfig( BuildEngineConfig() );
		engineDirty = false;
	}
	if( clearPending )
	{
		engine->Clear();
		presenter.Clear();
		clearPending = false;
	}

	// visual settings
	vs.posX        = values[ P_POSX ];
	vs.posY        = values[ P_POSY ];
	vs.width       = 0.1f + values[ P_WIDTH ] * 0.9f;
	vs.size        = values[ P_SIZE ];
	vs.maxLines    = OptIndex( values[ P_MAXLINES ], 6 ) + 1;
	vs.align       = (Align)OptIndex( values[ P_ALIGN ], 3 );
	vs.vanchor     = (VAnchor)OptIndex( values[ P_ANCHOR ], 3 );
	vs.lineSpacing = 0.8f + values[ P_LINESPACING ] * 1.2f;
	vs.mode        = OptIndex( values[ P_MODE ], 2 );
	vs.holdSec     = values[ P_HOLD ] >= 0.999f ? -1.0f : values[ P_HOLD ] * 30.0f;
	vs.fadeSec     = values[ P_FADE ] * 3.0f;
	vs.style       = currentStyle;
	vs.font        = OptIndex( values[ P_FONT ], (int)GetFonts().size() );
	vs.fontFile    = fontFile;
	vs.fill[ 0 ]   = values[ P_FILL_R ];
	vs.fill[ 1 ]   = values[ P_FILL_G ];
	vs.fill[ 2 ]   = values[ P_FILL_B ];
	vs.fill[ 3 ]   = values[ P_FILL_A ];
	vs.effect[ 0 ] = values[ P_FX_R ];
	vs.effect[ 1 ] = values[ P_FX_G ];
	vs.effect[ 2 ] = values[ P_FX_B ];
	vs.outline     = values[ P_OUTLINE ];
	vs.shadow      = values[ P_SHADOW ];
	vs.box         = values[ P_BOX ];
	vs.uppercase   = values[ P_UPPERCASE ] > 0.5f;
	vs.showPartial = values[ P_SHOW_LIVE ] > 0.5f;
	vs.animate     = values[ P_ANIMATE ] > 0.5f;
	vs.showStatus  = values[ P_STATUS ] > 0.5f;
	vs.preview     = values[ P_PREVIEW ] > 0.5f;

	presenter.Update( engine->Snapshot(), vs, now );

	glClearColor( 0.0f, 0.0f, 0.0f, 0.0f );
	glClear( GL_COLOR_BUFFER_BIT );
	presenter.Render( vs, (float)currentViewport.width, (float)currentViewport.height, now );
	return FF_SUCCESS;
}

FFResult TextTranslate::SetFloatParameter( unsigned int index, float value )
{
	if( index >= P_COUNT )
		return FF_FAIL;
	switch( index )
	{
	case P_CLEAR:
		if( value > 0.5f )
			clearPending = true;
		values[ index ] = value;
		return FF_SUCCESS;
	case P_STYLE:
	{
		int s = OptIndex( value, (int)GetStyles().size() );
		if( s != currentStyle )
			ApplyStylePreset( s, true );
		return FF_SUCCESS;
	}
	default:
		break;
	}
	if( values[ index ] == value )
		return FF_SUCCESS;
	values[ index ] = value;
	if( index <= P_CLEAR )
		engineDirty = true;
	return FF_SUCCESS;
}

float TextTranslate::GetFloatParameter( unsigned int index )
{
	if( index >= P_COUNT )
		return 0.0f;
	return values[ index ];
}

FFResult TextTranslate::SetTextParameter( unsigned int index, const char* value )
{
	std::string v = value ? value : "";
	switch( index )
	{
	case P_GLOSSARY:
		if( v != glossary )
			glossary = v, engineDirty = true;
		return FF_SUCCESS;
	case P_MODEL_FILE:
		if( v != modelFile )
			modelFile = v, engineDirty = true;
		return FF_SUCCESS;
	case P_FONT_FILE:
		fontFile = v;
		return FF_SUCCESS;
	default:
		return FF_FAIL;
	}
}

char* TextTranslate::GetTextParameter( unsigned int index )
{
	switch( index )
	{
	case P_GLOSSARY:
		textBuf = glossary;
		break;
	case P_MODEL_FILE:
		textBuf = modelFile;
		break;
	case P_FONT_FILE:
		textBuf = fontFile;
		break;
	default:
		return (char*)FF_FAIL;
	}
	return const_cast< char* >( textBuf.c_str() );
}
