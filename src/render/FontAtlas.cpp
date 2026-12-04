// TextTranslateArena - signed distance field glyph atlas (stb_truetype)
// MIT License - (c) 2026 Tiago Ventura
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"

#include "FontAtlas.h"
#include <algorithm>
#include <cstring>

namespace tta
{
struct FontAtlas::FontData
{
	std::vector< unsigned char > owned;
	const unsigned char* data = nullptr;
	stbtt_fontinfo info;
	float scale = 1.0f;
};

FontAtlas::FontAtlas() :
	pixels( (size_t)kAtlas * kAtlas, 0 )
{
}

FontAtlas::~FontAtlas() = default;

static bool InitFont( FontAtlas::FontData& fd, const unsigned char* data )
{
	int offset = stbtt_GetFontOffsetForIndex( data, 0 );
	if( offset < 0 )
		return false;
	if( !stbtt_InitFont( &fd.info, data, offset ) )
		return false;
	fd.data  = data;
	fd.scale = stbtt_ScaleForPixelHeight( &fd.info, (float)FontAtlas::kBasePx );
	return true;
}

bool FontAtlas::SetFont( const unsigned char* data, size_t size )
{
	if( !data || size < 100 )
		return false;
	std::unique_ptr< FontData > fd( new FontData );
	fd->owned.assign( data, data + size );
	if( !InitFont( *fd, fd->owned.data() ) )
		return false;
	primary = std::move( fd );
	int a, d, g;
	stbtt_GetFontVMetrics( &primary->info, &a, &d, &g );
	ascent  = a * primary->scale;
	descent = d * primary->scale;
	lineGap = g * primary->scale;
	Reset();
	return true;
}

bool FontAtlas::SetFallback( const unsigned char* data, size_t size )
{
	if( !data || size < 100 )
		return false;
	std::unique_ptr< FontData > fd( new FontData );
	if( !InitFont( *fd, data ) )
		return false;
	fallback = std::move( fd );
	if( !primary )
	{
		int a, d, g;
		stbtt_GetFontVMetrics( &fallback->info, &a, &d, &g );
		ascent  = a * fallback->scale;
		descent = d * fallback->scale;
		lineGap = g * fallback->scale;
	}
	Reset();
	return true;
}

void FontAtlas::Reset()
{
	glyphs.clear();
	std::fill( pixels.begin(), pixels.end(), (unsigned char)0 );
	penX = penY = 1;
	rowH        = 0;
	overflow    = false;
	dirtyMin    = 0;
	dirtyMax    = kAtlas - 1;
	generation++;
}

const Glyph& FontAtlas::Get( char32_t cp )
{
	auto it = glyphs.find( cp );
	if( it != glyphs.end() )
		return it->second;

	FontData* fd = nullptr;
	int gi       = 0;
	int fontIdx  = 0;
	if( primary )
	{
		gi = stbtt_FindGlyphIndex( &primary->info, (int)cp );
		if( gi )
			fd = primary.get();
	}
	if( !fd && fallback )
	{
		gi = stbtt_FindGlyphIndex( &fallback->info, (int)cp );
		if( gi )
		{
			fd      = fallback.get();
			fontIdx = 1;
		}
	}
	if( !fd )
	{
		// last resort: '?' from whatever font we have
		if( cp != U'?' )
		{
			Glyph q      = Get( U'?' );
			glyphs[ cp ] = q;
			return glyphs[ cp ];
		}
		glyphs[ cp ] = empty;
		return glyphs[ cp ];
	}

	Glyph g;
	g.font = fontIdx;
	int adv, lsb;
	stbtt_GetGlyphHMetrics( &fd->info, gi, &adv, &lsb );
	g.advance = adv * fd->scale;

	int w = 0, h = 0, xoff = 0, yoff = 0;
	unsigned char* sdf = stbtt_GetGlyphSDF( &fd->info, fd->scale, gi, kPad, (unsigned char)kOnEdge, DistScale(), &w, &h, &xoff, &yoff );
	if( sdf && w > 0 && h > 0 )
	{
		if( penX + w + 1 >= kAtlas )
		{
			penX = 1;
			penY += rowH + 1;
			rowH = 0;
		}
		if( penY + h + 1 >= kAtlas )
		{
			overflow = true;
			stbtt_FreeSDF( sdf, nullptr );
			glyphs[ cp ] = empty;
			return glyphs[ cp ];
		}
		for( int y = 0; y < h; ++y )
			std::memcpy( &pixels[ (size_t)( penY + y ) * kAtlas + penX ], sdf + (size_t)y * w, (size_t)w );
		g.valid = true;
		g.x0    = (float)xoff;
		g.y0    = (float)yoff;
		g.x1    = (float)( xoff + w );
		g.y1    = (float)( yoff + h );
		g.u0    = (float)penX / kAtlas;
		g.v0    = (float)penY / kAtlas;
		g.u1    = (float)( penX + w ) / kAtlas;
		g.v1    = (float)( penY + h ) / kAtlas;
		dirtyMin = std::min( dirtyMin, penY );
		dirtyMax = std::max( dirtyMax, penY + h );
		penX += w + 1;
		rowH = std::max( rowH, h );
	}
	if( sdf )
		stbtt_FreeSDF( sdf, nullptr );
	glyphs[ cp ] = g;
	return glyphs[ cp ];
}

float FontAtlas::Kern( char32_t a, char32_t b )
{
	const int fa = Get( a ).font;
	const int fb = Get( b ).font;
	if( fa != fb )
		return 0.0f;
	FontData* fd = fa == 0 ? primary.get() : fallback.get();
	if( !fd )
		return 0.0f;
	return stbtt_GetCodepointKernAdvance( &fd->info, (int)a, (int)b ) * fd->scale;
}

}// namespace tta
