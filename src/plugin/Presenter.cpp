// TextTranslateArena - turns engine snapshots into rendered captions
// MIT License - (c) 2026 Tiago Ventura
#include "Presenter.h"
#include "../engine/ModelManager.h"
#include <algorithm>
#include <map>

const unsigned char* GetEmbeddedFont( int index, size_t* size );// generated (fonts.cpp)

namespace tta
{
const std::vector< StylePreset >& GetStyles()
{
	static const std::vector< StylePreset > styles = {
		// name                      fill                 effect                 outline shadow box  shadowKind         boxMode          radius karaoke
		{ "Classic (outline)", { 1, 1, 1 }, { 0, 0, 0 }, 0.35f, 0.0f, 0.0f, ShadowKind::Hard, BoxMode::None, 0.0f, false },
		{ "TV box", { 1, 1, 1 }, { 0, 0, 0 }, 0.0f, 0.0f, 0.75f, ShadowKind::None, BoxMode::PerLine, 0.06f, false },
		{ "Cinema yellow", { 1.0f, 0.86f, 0.15f }, { 0, 0, 0 }, 0.3f, 0.6f, 0.0f, ShadowKind::Hard, BoxMode::None, 0.0f, false },
		{ "Soft shadow", { 1, 1, 1 }, { 0, 0, 0 }, 0.0f, 0.85f, 0.0f, ShadowKind::Soft, BoxMode::None, 0.0f, false },
		{ "Neon glow", { 1, 1, 1 }, { 0.1f, 0.85f, 1.0f }, 0.0f, 0.9f, 0.0f, ShadowKind::Glow, BoxMode::None, 0.0f, false },
		{ "Karaoke highlight", { 1, 1, 1 }, { 1.0f, 0.78f, 0.1f }, 0.3f, 0.0f, 0.0f, ShadowKind::Hard, BoxMode::None, 0.0f, true },
		{ "Lower third", { 1, 1, 1 }, { 0.05f, 0.07f, 0.16f }, 0.0f, 0.0f, 0.85f, ShadowKind::None, BoxMode::Block, 0.25f, false },
		{ "Minimal", { 1, 1, 1 }, { 0, 0, 0 }, 0.0f, 0.0f, 0.0f, ShadowKind::None, BoxMode::None, 0.0f, false },
	};
	return styles;
}

const std::vector< FontChoice >& GetFonts()
{
	static const std::vector< FontChoice > fonts = {
		{ "Sans", 0 },
		{ "Sans Bold", 1 },
		{ "Condensed Bold", 2 },
		{ "Serif", 3 },
		{ "Mono Bold", 4 },
		{ "Custom font file", -1 },
	};
	return fonts;
}

Presenter::Presenter()
{
	size_t n            = 0;
	const unsigned char* d = GetEmbeddedFont( 0, &n );
	atlas.SetFallback( d, n );
}

bool Presenter::InitGL()
{
	glReady = renderer.InitGL();
	return glReady;
}

void Presenter::ReleaseGL()
{
	renderer.ReleaseGL();
	glReady = false;
	atlas.Reset();// force full re-upload next time
}

void Presenter::Clear()
{
	paragraphStart = lastSnap.committedTotal;
	words.clear();
	wordPhrase.clear();
	wordIndexInPhrase.clear();
	lastVersion = 0;
}

void Presenter::EnsureFont( const VisualSettings& vs )
{
	int f = std::max( 0, std::min( vs.font, (int)GetFonts().size() - 1 ) );
	if( f == loadedFont && ( GetFonts()[ f ].embeddedIndex >= 0 || vs.fontFile == loadedFontFile ) )
		return;
	loadedFont     = f;
	loadedFontFile = vs.fontFile;
	bool ok        = false;
	if( GetFonts()[ f ].embeddedIndex >= 0 )
	{
		size_t n = 0;
		const unsigned char* d = GetEmbeddedFont( GetFonts()[ f ].embeddedIndex, &n );
		ok                     = atlas.SetFont( d, n );
	}
	else if( !vs.fontFile.empty() )
	{
		std::vector< unsigned char > bytes;
		if( ReadFileBytes( vs.fontFile, bytes ) )
			ok = atlas.SetFont( bytes.data(), bytes.size() );
	}
	if( !ok )
	{
		size_t n = 0;
		const unsigned char* d = GetEmbeddedFont( 1, &n );
		atlas.SetFont( d, n );
	}
}

void Presenter::Update( const CaptionSnapshot& snap, const VisualSettings& vs, double now )
{
	status       = snap.status;
	statusKind   = snap.statusKind;
	uiLang       = snap.uiLanguage;
	lastActivity = snap.lastActivity;

	bool changed = snap.version != lastVersion || vs.mode != lastMode || vs.showPartial != lastShowPartial;

	// paragraph expiry: after the hold + fade time, the old text is gone for good
	if( vs.holdSec >= 0.0f && snap.partial.empty() && now - snap.lastActivity > vs.holdSec + vs.fadeSec )
	{
		if( paragraphStart != snap.committedTotal )
		{
			paragraphStart = snap.committedTotal;
			changed        = true;
		}
	}
	if( paragraphStart > snap.committedTotal )// engine was cleared/restarted
		paragraphStart = snap.committedTotal;
	lastSnap = snap;
	if( !changed )
		return;
	lastVersion     = snap.version;
	lastMode        = vs.mode;
	lastShowPartial = vs.showPartial;

	// ---- collect phrases --------------------------------------------------------
	struct Src
	{
		int64_t pid;
		std::string text;
	};
	std::vector< Src > src;
	const uint64_t firstId = snap.committedTotal - snap.committed.size();
	for( size_t i = 0; i < snap.committed.size(); ++i )
	{
		uint64_t gid = firstId + i;
		if( gid >= paragraphStart )
			src.push_back( { (int64_t)gid, snap.committed[ i ] } );
	}
	const bool hasPartial = vs.showPartial && !snap.partial.empty();
	if( vs.mode == 1 )
	{
		if( hasPartial )
			src.clear();
		else if( src.size() > 1 )
			src.erase( src.begin(), src.end() - 1 );
	}
	else if( src.size() > 12 )
		src.erase( src.begin(), src.end() - 12 );
	if( hasPartial )
		src.push_back( { -1, snap.partial } );

	// ---- old births --------------------------------------------------------------
	std::map< std::pair< int64_t, int >, double > oldCommitted;
	std::vector< std::pair< std::string, double > > oldPartial;
	int64_t maxOldPid = -1;
	for( size_t i = 0; i < words.size(); ++i )
	{
		if( wordPhrase[ i ] >= 0 )
		{
			oldCommitted[ { wordPhrase[ i ], wordIndexInPhrase[ i ] } ] = words[ i ].birth;
			maxOldPid = std::max( maxOldPid, wordPhrase[ i ] );
		}
		else
			oldPartial.push_back( { ToLowerUtf8( words[ i ].text ), words[ i ].birth } );
	}

	std::vector< DisplayWord > nw;
	std::vector< int64_t > np;
	std::vector< int > ni;
	for( auto& s : src )
	{
		std::vector< std::string > ws = SplitWords( s.text );
		for( int k = 0; k < (int)ws.size(); ++k )
		{
			DisplayWord dw;
			dw.text    = ws[ k ];
			dw.partial = s.pid < 0;
			dw.birth   = now;
			if( s.pid >= 0 )
			{
				auto it = oldCommitted.find( { s.pid, k } );
				if( it != oldCommitted.end() )
					dw.birth = it->second;
				else if( s.pid > maxOldPid && k < (int)oldPartial.size() && oldPartial[ k ].first == ToLowerUtf8( ws[ k ] ) )
					dw.birth = oldPartial[ k ].second;// partial became final, same word
				else if( words.empty() && lastVersion == 0 )
					dw.birth = now;
			}
			else if( k < (int)oldPartial.size() && oldPartial[ k ].first == ToLowerUtf8( ws[ k ] ) )
				dw.birth = oldPartial[ k ].second;
			nw.push_back( dw );
			np.push_back( s.pid );
			ni.push_back( k );
		}
	}
	words.swap( nw );
	wordPhrase.swap( np );
	wordIndexInPhrase.swap( ni );
}

void Presenter::BuildStyle( const VisualSettings& vs, float textPx, RenderStyle& rs, LayoutSettings& ls ) const
{
	const auto& styles  = GetStyles();
	const StylePreset& p = styles[ std::max( 0, std::min( vs.style, (int)styles.size() - 1 ) ) ];
	const float black[ 3 ] = { 0, 0, 0 };
	const float* fx        = p.karaoke ? black : vs.effect;

	rs.fillAlpha = vs.fill[ 3 ];
	rs.outlinePx = vs.outline * 0.12f * textPx;
	for( int i = 0; i < 3; ++i )
	{
		rs.outlineColor[ i ] = fx[ i ];
		rs.shadowColor[ i ]  = fx[ i ];
		rs.boxColor[ i ]     = fx[ i ];
		rs.highlight[ i ]    = vs.effect[ i ];
		ls.fill[ i ]         = vs.fill[ i ];
	}
	rs.shadow          = vs.shadow > 0.0f ? ( p.shadowKind != ShadowKind::None ? p.shadowKind : ShadowKind::Soft ) : ShadowKind::None;
	rs.shadowAmount    = std::min( 1.0f, vs.shadow );
	rs.shadowOffset[ 0 ] = 0.05f * textPx;
	rs.shadowOffset[ 1 ] = -0.05f * textPx;
	rs.shadowSoftPx    = ( rs.shadow == ShadowKind::Glow ? 0.17f : 0.09f ) * textPx;
	rs.boxAlpha        = vs.box;
	rs.boxRadiusPx     = p.radiusEm * textPx;
	ls.boxMode         = vs.box > 0.0f ? ( p.boxMode != BoxMode::None ? p.boxMode : BoxMode::PerLine ) : BoxMode::None;
	ls.karaoke         = p.karaoke;
}

void Presenter::Render( const VisualSettings& vs, float w, float h, double now )
{
	if( !glReady || w < 2 || h < 2 )
		return;
	EnsureFont( vs );

	const float textPx = h * ( 0.02f + std::max( 0.0f, std::min( 1.0f, vs.size ) ) * 0.18f );
	LayoutSettings ls;
	RenderStyle rs;
	BuildStyle( vs, textPx, rs, ls );
	ls.viewportW   = w;
	ls.viewportH   = h;
	ls.posX        = vs.posX;
	ls.posY        = vs.posY;
	ls.boxWidth    = vs.width;
	ls.textPx      = textPx;
	ls.maxLines    = vs.maxLines;
	ls.lineSpacing = vs.lineSpacing;
	ls.align       = vs.align;
	ls.vanchor     = vs.vanchor;
	ls.uppercase   = vs.uppercase;
	ls.animate     = vs.animate;
	ls.partialAlpha = vs.animate ? 0.9f : 1.0f;
	ls.now         = now;

	const std::vector< DisplayWord >* list = &words;
	std::vector< DisplayWord > preview;
	float global = 1.0f;
	if( words.empty() && vs.preview )
	{
		const char* sample = uiLang == "pt" ? "Exemplo de legenda em tempo real. Ajusta a posição, o tamanho e o estilo." : "Live subtitle preview. Adjust the position, size and style.";
		for( auto& s : SplitWords( sample ) )
			preview.push_back( { s, -100.0, false } );
		list = &preview;
	}
	else if( vs.holdSec >= 0.0f && !words.empty() )
	{
		bool live = !words.empty() && wordPhrase.back() < 0;
		if( !live )
		{
			double t = now - lastActivity - vs.holdSec;
			global   = vs.fadeSec > 0.001f ? (float)std::max( 0.0, std::min( 1.0, 1.0 - t / vs.fadeSec ) ) : ( t > 0 ? 0.0f : 1.0f );
		}
	}
	rs.globalAlpha = global;

	LayoutResult lr;
	if( !LayoutCaption( atlas, *list, ls, lr ) )
	{
		atlas.Reset();
		LayoutCaption( atlas, *list, ls, lr );
	}
	renderer.Draw( atlas, lr, rs, w, h );

	// ---- status line (model download, errors, pause) ----------------------------
	if( vs.showStatus && !status.empty() )
	{
		std::vector< DisplayWord > sw;
		for( auto& s : SplitWords( status ) )
			sw.push_back( { s, -100.0, false } );
		LayoutSettings ss;
		ss.viewportW = w;
		ss.viewportH = h;
		ss.posX      = 0.5f;
		ss.posY      = 0.97f;
		ss.boxWidth  = 0.94f;
		ss.textPx    = std::max( 14.0f, h * 0.028f );
		ss.maxLines  = 3;
		ss.align     = Align::Left;
		ss.vanchor   = VAnchor::Top;
		ss.animate   = false;
		ss.boxMode   = BoxMode::PerLine;
		if( statusKind == 2 )
			ss.fill[ 0 ] = 1.0f, ss.fill[ 1 ] = 0.45f, ss.fill[ 2 ] = 0.35f;
		else if( statusKind == 1 )
			ss.fill[ 0 ] = 1.0f, ss.fill[ 1 ] = 0.85f, ss.fill[ 2 ] = 0.3f;
		RenderStyle st;
		st.boxAlpha    = 0.6f;
		st.boxRadiusPx = ss.textPx * 0.15f;
		LayoutResult slr;
		if( LayoutCaption( atlas, sw, ss, slr ) )
			renderer.Draw( atlas, slr, st, w, h );
	}
}

}// namespace tta
