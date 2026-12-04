// TextTranslateArena - OpenGL renderer for SDF captions (GL 4.1 core)
// MIT License - (c) 2026 Tiago Ventura
#include "TextRenderer.h"
#include <algorithm>
#include <cstdio>

namespace tta
{
static const char* kTextVS = R"(#version 410 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
layout(location = 3) in float aHL;
uniform vec2 uViewport;
uniform vec2 uOffset;
out vec2 vUV;
out vec4 vColor;
out float vHL;
void main()
{
	vec2 p = ( aPos + uOffset ) / uViewport * 2.0 - 1.0;
	gl_Position = vec4( p, 0.0, 1.0 );
	vUV = aUV;
	vColor = aColor;
	vHL = aHL;
}
)";

static const char* kTextFS = R"(#version 410 core
in vec2 vUV;
in vec4 vColor;
in float vHL;
uniform sampler2D uAtlas;
uniform float uDistToPx;
uniform int uPass;
uniform int uShadowKind;
uniform vec4 uShadow;
uniform float uSoft;
uniform float uOutline;
uniform vec3 uOutlineColor;
uniform vec3 uHighlight;
uniform float uFillAlpha;
uniform float uGlobal;
out vec4 fragColor;
void main()
{
	float v  = texture( uAtlas, vUV ).r;
	float d  = ( v - 0.50196 ) * uDistToPx;
	float wa = vColor.a * uGlobal;
	if( uPass == 0 )
	{
		float a;
		if( uShadowKind == 1 )
			a = clamp( d + uOutline + 0.5, 0.0, 1.0 );
		else if( uShadowKind == 2 )
			a = smoothstep( -uSoft, uSoft * 0.3, d + uOutline );
		else
		{
			float t = clamp( 1.0 + ( d + uOutline ) / uSoft, 0.0, 1.0 );
			a = t * t * ( 3.0 - 2.0 * t ) * 0.9;
		}
		a *= uShadow.a * wa;
		fragColor = vec4( uShadow.rgb * a, a );
	}
	else
	{
		float fa = clamp( d + 0.5, 0.0, 1.0 ) * uFillAlpha;
		vec3 fc  = mix( vColor.rgb, uHighlight, vHL );
		vec4 f   = vec4( fc * fa, fa );
		float oa = uOutline > 0.0 ? clamp( d + uOutline + 0.5, 0.0, 1.0 ) : 0.0;
		vec4 o   = vec4( uOutlineColor * oa, oa );
		fragColor = ( f + o * ( 1.0 - f.a ) ) * wa;
	}
}
)";

static const char* kBoxVS = R"(#version 410 core
layout(location = 0) in vec2 aPos;
layout(location = 1) in vec2 aLocal;
layout(location = 2) in vec2 aHalf;
uniform vec2 uViewport;
out vec2 vLocal;
out vec2 vHalf;
void main()
{
	gl_Position = vec4( aPos / uViewport * 2.0 - 1.0, 0.0, 1.0 );
	vLocal = aLocal;
	vHalf = aHalf;
}
)";

static const char* kBoxFS = R"(#version 410 core
in vec2 vLocal;
in vec2 vHalf;
uniform float uRadius;
uniform vec4 uColor;
out vec4 fragColor;
void main()
{
	float r  = min( uRadius, min( vHalf.x, vHalf.y ) );
	vec2 q   = abs( vLocal ) - vHalf + r;
	float dd = length( max( q, 0.0 ) ) + min( max( q.x, q.y ), 0.0 ) - r;
	float a  = clamp( 0.5 - dd, 0.0, 1.0 );
	fragColor = uColor * a;
}
)";

static GLuint Compile( GLenum type, const char* src )
{
	GLuint s = glCreateShader( type );
	glShaderSource( s, 1, &src, nullptr );
	glCompileShader( s );
	GLint ok = 0;
	glGetShaderiv( s, GL_COMPILE_STATUS, &ok );
	if( !ok )
	{
		char log[ 1024 ];
		glGetShaderInfoLog( s, sizeof( log ), nullptr, log );
		fprintf( stderr, "[TextTranslate] shader error: %s\n", log );
		glDeleteShader( s );
		return 0;
	}
	return s;
}

static GLuint Link( const char* vs, const char* fs )
{
	GLuint v = Compile( GL_VERTEX_SHADER, vs );
	GLuint f = Compile( GL_FRAGMENT_SHADER, fs );
	if( !v || !f )
	{
		if( v )
			glDeleteShader( v );
		if( f )
			glDeleteShader( f );
		return 0;
	}
	GLuint p = glCreateProgram();
	glAttachShader( p, v );
	glAttachShader( p, f );
	glLinkProgram( p );
	glDeleteShader( v );
	glDeleteShader( f );
	GLint ok = 0;
	glGetProgramiv( p, GL_LINK_STATUS, &ok );
	if( !ok )
	{
		char log[ 1024 ];
		glGetProgramInfoLog( p, sizeof( log ), nullptr, log );
		fprintf( stderr, "[TextTranslate] link error: %s\n", log );
		glDeleteProgram( p );
		return 0;
	}
	return p;
}

bool TextRenderer::InitGL()
{
	textProg = Link( kTextVS, kTextFS );
	boxProg  = Link( kBoxVS, kBoxFS );
	if( !textProg || !boxProg )
	{
		ReleaseGL();
		return false;
	}
	glGenVertexArrays( 1, &vao );
	glGenBuffers( 1, &vbo );
	glBindVertexArray( vao );
	glBindBuffer( GL_ARRAY_BUFFER, vbo );
	const GLsizei stride = 9 * sizeof( float );
	glEnableVertexAttribArray( 0 );
	glVertexAttribPointer( 0, 2, GL_FLOAT, GL_FALSE, stride, (void*)0 );
	glEnableVertexAttribArray( 1 );
	glVertexAttribPointer( 1, 2, GL_FLOAT, GL_FALSE, stride, (void*)( 2 * sizeof( float ) ) );
	glEnableVertexAttribArray( 2 );
	glVertexAttribPointer( 2, 4, GL_FLOAT, GL_FALSE, stride, (void*)( 4 * sizeof( float ) ) );
	glEnableVertexAttribArray( 3 );
	glVertexAttribPointer( 3, 1, GL_FLOAT, GL_FALSE, stride, (void*)( 8 * sizeof( float ) ) );

	glGenVertexArrays( 1, &boxVao );
	glGenBuffers( 1, &boxVbo );
	glBindVertexArray( boxVao );
	glBindBuffer( GL_ARRAY_BUFFER, boxVbo );
	const GLsizei bstride = 6 * sizeof( float );
	glEnableVertexAttribArray( 0 );
	glVertexAttribPointer( 0, 2, GL_FLOAT, GL_FALSE, bstride, (void*)0 );
	glEnableVertexAttribArray( 1 );
	glVertexAttribPointer( 1, 2, GL_FLOAT, GL_FALSE, bstride, (void*)( 2 * sizeof( float ) ) );
	glEnableVertexAttribArray( 2 );
	glVertexAttribPointer( 2, 2, GL_FLOAT, GL_FALSE, bstride, (void*)( 4 * sizeof( float ) ) );
	glBindVertexArray( 0 );
	glBindBuffer( GL_ARRAY_BUFFER, 0 );

	glGenTextures( 1, &atlasTex );
	glBindTexture( GL_TEXTURE_2D, atlasTex );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
	glTexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_R8, FontAtlas::kAtlas, FontAtlas::kAtlas, 0, GL_RED, GL_UNSIGNED_BYTE, nullptr );
	glBindTexture( GL_TEXTURE_2D, 0 );
	atlasGen = 0;
	return true;
}

void TextRenderer::ReleaseGL()
{
	if( textProg )
		glDeleteProgram( textProg );
	if( boxProg )
		glDeleteProgram( boxProg );
	if( vbo )
		glDeleteBuffers( 1, &vbo );
	if( vao )
		glDeleteVertexArrays( 1, &vao );
	if( boxVbo )
		glDeleteBuffers( 1, &boxVbo );
	if( boxVao )
		glDeleteVertexArrays( 1, &boxVao );
	if( atlasTex )
		glDeleteTextures( 1, &atlasTex );
	textProg = boxProg = vao = vbo = boxVao = boxVbo = atlasTex = 0;
}

void TextRenderer::UploadAtlas( FontAtlas& atlas )
{
	int y0 = atlas.DirtyMin(), y1 = atlas.DirtyMax();
	if( atlas.Generation() != atlasGen )
	{
		y0       = 0;
		y1       = FontAtlas::kAtlas - 1;
		atlasGen = atlas.Generation();
	}
	if( y0 > y1 )
		return;
	y1 = std::min( y1, FontAtlas::kAtlas - 1 );
	glBindTexture( GL_TEXTURE_2D, atlasTex );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 1 );
	glTexSubImage2D( GL_TEXTURE_2D, 0, 0, y0, FontAtlas::kAtlas, y1 - y0 + 1, GL_RED, GL_UNSIGNED_BYTE, atlas.Pixels().data() + (size_t)y0 * FontAtlas::kAtlas );
	glPixelStorei( GL_UNPACK_ALIGNMENT, 4 );
	glBindTexture( GL_TEXTURE_2D, 0 );
	atlas.ClearDirty();
}

void TextRenderer::Draw( FontAtlas& atlas, const LayoutResult& layout, const RenderStyle& st, float vw, float vh )
{
	if( !textProg || ( layout.glyphs.empty() && layout.boxes.empty() ) || st.globalAlpha <= 0.001f )
		return;
	UploadAtlas( atlas );

	glEnable( GL_BLEND );
	glBlendFuncSeparate( GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA );
	glBlendEquation( GL_FUNC_ADD );

	// ---- boxes ----------------------------------------------------------------
	if( !layout.boxes.empty() && st.boxAlpha > 0.001f )
	{
		boxVerts.clear();
		for( const BoxQuad& b : layout.boxes )
		{
			float cx = ( b.x0 + b.x1 ) * 0.5f, cy = ( b.y0 + b.y1 ) * 0.5f;
			float hx = ( b.x1 - b.x0 ) * 0.5f, hy = ( b.y1 - b.y0 ) * 0.5f;
			float ex = hx + 1.0f, ey = hy + 1.0f;
			const float c[ 4 ][ 2 ] = { { -ex, -ey }, { ex, -ey }, { ex, ey }, { -ex, ey } };
			const int idx[ 6 ]      = { 0, 1, 2, 0, 2, 3 };
			for( int i : idx )
			{
				boxVerts.push_back( cx + c[ i ][ 0 ] );
				boxVerts.push_back( cy + c[ i ][ 1 ] );
				boxVerts.push_back( c[ i ][ 0 ] );
				boxVerts.push_back( c[ i ][ 1 ] );
				boxVerts.push_back( hx );
				boxVerts.push_back( hy );
			}
		}
		glUseProgram( boxProg );
		glUniform2f( glGetUniformLocation( boxProg, "uViewport" ), vw, vh );
		glUniform1f( glGetUniformLocation( boxProg, "uRadius" ), st.boxRadiusPx );
		float a = st.boxAlpha * st.globalAlpha;
		glUniform4f( glGetUniformLocation( boxProg, "uColor" ), st.boxColor[ 0 ] * a, st.boxColor[ 1 ] * a, st.boxColor[ 2 ] * a, a );
		glBindVertexArray( boxVao );
		glBindBuffer( GL_ARRAY_BUFFER, boxVbo );
		glBufferData( GL_ARRAY_BUFFER, boxVerts.size() * sizeof( float ), boxVerts.data(), GL_STREAM_DRAW );
		glDrawArrays( GL_TRIANGLES, 0, (GLsizei)( boxVerts.size() / 6 ) );
	}

	// ---- glyphs ---------------------------------------------------------------
	if( !layout.glyphs.empty() )
	{
		verts.clear();
		verts.reserve( layout.glyphs.size() * 6 * 9 );
		for( const GlyphQuad& q : layout.glyphs )
		{
			const float p[ 4 ][ 4 ] = { { q.x0, q.y0, q.u0, q.v0 }, { q.x1, q.y0, q.u1, q.v0 }, { q.x1, q.y1, q.u1, q.v1 }, { q.x0, q.y1, q.u0, q.v1 } };
			const int idx[ 6 ]      = { 0, 1, 2, 0, 2, 3 };
			for( int i : idx )
			{
				verts.push_back( p[ i ][ 0 ] );
				verts.push_back( p[ i ][ 1 ] );
				verts.push_back( p[ i ][ 2 ] );
				verts.push_back( p[ i ][ 3 ] );
				verts.push_back( q.r );
				verts.push_back( q.g );
				verts.push_back( q.b );
				verts.push_back( q.a );
				verts.push_back( q.hl );
			}
		}
		const float maxDist = ( FontAtlas::kPad - 1 ) * layout.scale;
		const float outline = std::min( st.outlinePx, maxDist * 0.8f );
		const float soft    = std::max( 0.5f, std::min( st.shadowSoftPx, maxDist - outline ) );

		glUseProgram( textProg );
		glUniform2f( glGetUniformLocation( textProg, "uViewport" ), vw, vh );
		glUniform1f( glGetUniformLocation( textProg, "uDistToPx" ), 255.0f / FontAtlas::DistScale() * layout.scale );
		glUniform1f( glGetUniformLocation( textProg, "uOutline" ), outline );
		glUniform3f( glGetUniformLocation( textProg, "uOutlineColor" ), st.outlineColor[ 0 ], st.outlineColor[ 1 ], st.outlineColor[ 2 ] );
		glUniform3f( glGetUniformLocation( textProg, "uHighlight" ), st.highlight[ 0 ], st.highlight[ 1 ], st.highlight[ 2 ] );
		glUniform1f( glGetUniformLocation( textProg, "uFillAlpha" ), st.fillAlpha );
		glUniform1f( glGetUniformLocation( textProg, "uGlobal" ), st.globalAlpha );
		glUniform1f( glGetUniformLocation( textProg, "uSoft" ), soft );
		glUniform4f( glGetUniformLocation( textProg, "uShadow" ), st.shadowColor[ 0 ], st.shadowColor[ 1 ], st.shadowColor[ 2 ], st.shadowAmount );
		glUniform1i( glGetUniformLocation( textProg, "uAtlas" ), 0 );
		glActiveTexture( GL_TEXTURE0 );
		glBindTexture( GL_TEXTURE_2D, atlasTex );
		glBindVertexArray( vao );
		glBindBuffer( GL_ARRAY_BUFFER, vbo );
		glBufferData( GL_ARRAY_BUFFER, verts.size() * sizeof( float ), verts.data(), GL_STREAM_DRAW );
		const GLsizei n = (GLsizei)( verts.size() / 9 );

		if( st.shadow != ShadowKind::None && st.shadowAmount > 0.001f )
		{
			glUniform1i( glGetUniformLocation( textProg, "uPass" ), 0 );
			glUniform1i( glGetUniformLocation( textProg, "uShadowKind" ), (int)st.shadow );
			if( st.shadow == ShadowKind::Glow )
				glUniform2f( glGetUniformLocation( textProg, "uOffset" ), 0.0f, 0.0f );
			else
				glUniform2f( glGetUniformLocation( textProg, "uOffset" ), st.shadowOffset[ 0 ], st.shadowOffset[ 1 ] );
			glDrawArrays( GL_TRIANGLES, 0, n );
			if( st.shadow == ShadowKind::Glow )// second glow pass = stronger neon
				glDrawArrays( GL_TRIANGLES, 0, n );
		}
		glUniform1i( glGetUniformLocation( textProg, "uPass" ), 1 );
		glUniform2f( glGetUniformLocation( textProg, "uOffset" ), 0.0f, 0.0f );
		glDrawArrays( GL_TRIANGLES, 0, n );
		glBindTexture( GL_TEXTURE_2D, 0 );
	}

	// restore default state (FFGL requirement)
	glBindVertexArray( 0 );
	glBindBuffer( GL_ARRAY_BUFFER, 0 );
	glUseProgram( 0 );
	glDisable( GL_BLEND );
	glBlendFunc( GL_ONE, GL_ZERO );
}

}// namespace tta
