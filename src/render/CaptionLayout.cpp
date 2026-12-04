// TextTranslateArena - caption layout (word wrap, alignment, per-word animation)
// MIT License - (c) 2026 Tiago Ventura
#include "CaptionLayout.h"
#include "../engine/TextUtils.h"
#include <algorithm>
#include <cmath>

namespace tta
{
namespace
{
struct WordMetrics
{
	std::u32string cps;
	float width = 0;// base px
	int src     = 0;
};

struct Line
{
	std::vector< int > words;// indices into metrics
	float width = 0;         // base px
};
}// namespace

bool LayoutCaption( FontAtlas& atlas, const std::vector< DisplayWord >& words, const LayoutSettings& s, LayoutResult& out )
{
	out.glyphs.clear();
	out.boxes.clear();
	out.lines = 0;
	const float scale = s.textPx / (float)FontAtlas::kBasePx;
	out.scale         = scale;
	if( words.empty() )
		return true;

	const float spaceW = atlas.Get( U' ' ).advance;
	const float maxW   = std::max( 10.0f, s.boxWidth * s.viewportW ) / scale;

	// ---- measure -------------------------------------------------------------
	std::vector< WordMetrics > m;
	m.reserve( words.size() );
	for( size_t i = 0; i < words.size(); ++i )
	{
		WordMetrics wm;
		wm.cps = Utf8ToU32( s.uppercase ? ToUpperUtf8( words[ i ].text ) : words[ i ].text );
		wm.src = (int)i;
		float w = 0;
		for( size_t k = 0; k < wm.cps.size(); ++k )
		{
			w += atlas.Get( wm.cps[ k ] ).advance;
			if( k + 1 < wm.cps.size() )
				w += atlas.Kern( wm.cps[ k ], wm.cps[ k + 1 ] );
		}
		wm.width = w;
		if( wm.cps.empty() )
			continue;
		// very long word: split into chunks that fit
		if( w > maxW && wm.cps.size() > 1 )
		{
			std::u32string cur;
			float cw = 0;
			for( char32_t c : wm.cps )
			{
				float a = atlas.Get( c ).advance;
				if( cw + a > maxW && !cur.empty() )
				{
					WordMetrics part;
					part.cps   = cur;
					part.width = cw;
					part.src   = (int)i;
					m.push_back( part );
					cur.clear();
					cw = 0;
				}
				cur.push_back( c );
				cw += a;
			}
			wm.cps   = cur;
			wm.width = cw;
		}
		m.push_back( wm );
	}
	if( atlas.Overflowed() )
		return false;

	// ---- wrap ----------------------------------------------------------------
	std::vector< Line > lines;
	Line cur;
	for( int i = 0; i < (int)m.size(); ++i )
	{
		float add = ( cur.words.empty() ? 0.0f : spaceW ) + m[ i ].width;
		if( !cur.words.empty() && cur.width + add > maxW )
		{
			lines.push_back( cur );
			cur = Line();
			add = m[ i ].width;
		}
		cur.words.push_back( i );
		cur.width += add;
	}
	if( !cur.words.empty() )
		lines.push_back( cur );
	if( (int)lines.size() > s.maxLines && s.maxLines > 0 )
		lines.erase( lines.begin(), lines.end() - s.maxLines );
	out.lines = (int)lines.size();

	// ---- position -------------------------------------------------------------
	const float ascent  = atlas.Ascent() * scale;
	const float descent = atlas.Descent() * scale;// negative
	const float lineH   = ( atlas.Ascent() - atlas.Descent() + atlas.LineGap() ) * scale * s.lineSpacing;
	const float textH   = ( ascent - descent ) + lineH * ( lines.size() - 1 );
	const float anchorX = s.posX * s.viewportW;
	const float anchorY = s.posY * s.viewportH;
	const float boxW    = s.boxWidth * s.viewportW;
	float topY;
	switch( s.vanchor )
	{
	case VAnchor::Bottom:
		topY = anchorY + textH;
		break;
	case VAnchor::Middle:
		topY = anchorY + textH * 0.5f;
		break;
	default:
		topY = anchorY;
		break;
	}

	const float padX = s.boxPadX * s.textPx;
	const float padY = s.boxPadY * s.textPx;
	float blockX0 = 1e9f, blockX1 = -1e9f;

	for( size_t li = 0; li < lines.size(); ++li )
	{
		const Line& ln     = lines[ li ];
		const float lineWpx = ln.width * scale;
		float x;
		switch( s.align )
		{
		case Align::Left:
			x = anchorX - boxW * 0.5f;
			break;
		case Align::Right:
			x = anchorX + boxW * 0.5f - lineWpx;
			break;
		default:
			x = anchorX - lineWpx * 0.5f;
			break;
		}
		const float baseline = topY - ascent - lineH * li;
		const float lineX0   = x;

		if( s.boxMode == BoxMode::PerLine )
			out.boxes.push_back( { lineX0 - padX, baseline + descent - padY, lineX0 + lineWpx + padX, baseline + ascent + padY * 0.5f } );
		blockX0 = std::min( blockX0, lineX0 );
		blockX1 = std::max( blockX1, lineX0 + lineWpx );

		for( size_t wi = 0; wi < ln.words.size(); ++wi )
		{
			const WordMetrics& wm  = m[ ln.words[ wi ] ];
			const DisplayWord& dw  = words[ wm.src ];
			const double age       = s.now - dw.birth;
			float alpha            = 1.0f;
			if( s.animate )
				alpha = (float)std::min( 1.0, std::max( 0.0, age / 0.18 ) );
			if( dw.partial )
				alpha *= s.partialAlpha;
			float hl = 0.0f;
			if( s.karaoke )
				hl = (float)std::min( 1.0, std::max( 0.0, 1.0 - ( age - 0.25 ) / 0.9 ) );
			// slight rise animation for new words
			float rise = s.animate ? ( 1.0f - alpha ) * 0.12f * s.textPx : 0.0f;

			for( size_t k = 0; k < wm.cps.size(); ++k )
			{
				const Glyph g = atlas.Get( wm.cps[ k ] );
				if( g.valid )
				{
					GlyphQuad q;
					q.x0 = x + g.x0 * scale;
					q.x1 = x + g.x1 * scale;
					q.y1 = baseline - g.y0 * scale - rise;
					q.y0 = baseline - g.y1 * scale - rise;
					q.u0 = g.u0;
					q.u1 = g.u1;
					q.v0 = g.v1;// v1 is the bottom row in the atlas (atlas rows go down)
					q.v1 = g.v0;
					q.r  = s.fill[ 0 ];
					q.g  = s.fill[ 1 ];
					q.b  = s.fill[ 2 ];
					q.a  = alpha;
					q.hl = hl;
					out.glyphs.push_back( q );
				}
				x += g.advance * scale;
				if( k + 1 < wm.cps.size() )
					x += atlas.Kern( wm.cps[ k ], wm.cps[ k + 1 ] ) * scale;
			}
			x += spaceW * scale;
		}
	}
	if( s.boxMode == BoxMode::Block && !lines.empty() )
	{
		float bx0 = blockX0, bx1 = blockX1;
		if( s.align == Align::Left )
			bx1 = std::max( bx1, bx0 );
		out.boxes.push_back( { bx0 - padX * 1.3f, topY - textH + descent * 0.0f - padY * 2.0f, bx1 + padX * 1.3f, topY + padY * 1.5f } );
	}
	return !atlas.Overflowed();
}

}// namespace tta
