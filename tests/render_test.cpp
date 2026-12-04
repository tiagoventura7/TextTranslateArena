// Offscreen render test (Linux / EGL): renders every style + layout variants to a PNG contact sheet.
//   render_test out.png
#include <GL/glew.h>
#include <EGL/egl.h>
#include <algorithm>
#include <cstdio>
#include <vector>

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "stb_image_write.h"

#include "plugin/Presenter.h"

using namespace tta;

int main( int argc, char** argv )
{
	const char* outPath = argc > 1 ? argv[ 1 ] : "render.png";
	const char* outDir  = argc > 2 ? argv[ 2 ] : nullptr;// optional: one RGBA png per case
	EGLDisplay dpy      = eglGetDisplay( EGL_DEFAULT_DISPLAY );
	EGLint maj, min;
	if( !eglInitialize( dpy, &maj, &min ) )
	{
		fprintf( stderr, "eglInitialize failed\n" );
		return 1;
	}
	const EGLint cfgAttr[] = { EGL_SURFACE_TYPE, EGL_PBUFFER_BIT, EGL_RENDERABLE_TYPE, EGL_OPENGL_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8, EGL_ALPHA_SIZE, 8, EGL_NONE };
	EGLConfig cfg;
	EGLint n;
	eglChooseConfig( dpy, cfgAttr, &cfg, 1, &n );
	const EGLint pbAttr[] = { EGL_WIDTH, 16, EGL_HEIGHT, 16, EGL_NONE };
	EGLSurface surf       = eglCreatePbufferSurface( dpy, cfg, pbAttr );
	eglBindAPI( EGL_OPENGL_API );
	const EGLint ctxAttr[] = { EGL_CONTEXT_MAJOR_VERSION, 4, EGL_CONTEXT_MINOR_VERSION, 1, EGL_CONTEXT_OPENGL_PROFILE_MASK, EGL_CONTEXT_OPENGL_CORE_PROFILE_BIT, EGL_NONE };
	EGLContext ctx         = eglCreateContext( dpy, cfg, EGL_NO_CONTEXT, ctxAttr );
	if( ctx == EGL_NO_CONTEXT || !eglMakeCurrent( dpy, surf, surf, ctx ) )
	{
		fprintf( stderr, "no GL 4.1 core context\n" );
		return 1;
	}
	glewExperimental = GL_TRUE;
	glewInit();
	glGetError();
	printf( "GL: %s / %s\n", glGetString( GL_VERSION ), glGetString( GL_RENDERER ) );

	const int W = 1280, H = 720;
	GLuint fbo, tex;
	glGenFramebuffers( 1, &fbo );
	glGenTextures( 1, &tex );
	glBindTexture( GL_TEXTURE_2D, tex );
	glTexImage2D( GL_TEXTURE_2D, 0, GL_RGBA8, W, H, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr );
	glBindFramebuffer( GL_FRAMEBUFFER, fbo );
	glFramebufferTexture2D( GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, tex, 0 );
	glViewport( 0, 0, W, H );


	struct Case
	{
		int style;
		VisualSettings vs;
		const char* label;
	};
	std::vector< Case > cases;
	for( int s = 0; s < (int)GetStyles().size(); ++s )
	{
		VisualSettings vs;
		const StylePreset& p = GetStyles()[ s ];
		vs.style             = s;
		for( int i = 0; i < 3; ++i )
			vs.fill[ i ] = p.fill[ i ], vs.effect[ i ] = p.effect[ i ];
		vs.outline = p.outline;
		vs.shadow  = p.shadow;
		vs.box     = p.box;
		cases.push_back( { s, vs, p.name } );
	}
	// layout variants
	{
		VisualSettings vs;
		vs.style = 1;
		vs.box   = 0.75f;
		vs.outline = 0;
		vs.posX  = 0.27f;
		vs.posY  = 0.92f;
		vs.width = 0.5f;
		vs.size  = 0.12f;
		vs.maxLines = 4;
		vs.align = Align::Left;
		vs.vanchor = VAnchor::Top;
		vs.font  = 3;
		cases.push_back( { 1, vs, "top-left, serif, 4 lines" } );
		VisualSettings v2;
		v2.uppercase = true;
		v2.size      = 0.4f;
		v2.font      = 2;
		v2.posY      = 0.5f;
		v2.vanchor   = VAnchor::Middle;
		v2.align     = Align::Right;
		v2.posX      = 0.55f;
		cases.push_back( { 0, v2, "uppercase condensed, big, right" } );
		VisualSettings v3;
		v3.font      = 4;
		v3.mode      = 1;
		v3.box       = 0.6f;
		v3.style     = 6;
		cases.push_back( { 6, v3, "mono, phrase mode" } );
	}

	const int cols = 3;
	const int rows = ( (int)cases.size() + cols - 1 ) / cols;
	std::vector< unsigned char > sheet( (size_t)W * cols * H * rows * 3, 40 );
	std::vector< unsigned char > px( (size_t)W * H * 4 );

	for( size_t ci = 0; ci < cases.size(); ++ci )
	{
		auto& c = cases[ ci ];
		// fake engine output: committed phrases + a live partial (to show the dimmed / highlighted words)
		CaptionSnapshot snap;
		snap.version        = 100 + ci;
		snap.committed      = { "Olá a todos, sejam bem-vindos ao concerto.", "Esta noite vamos ouvir música ao vivo" };
		snap.committedTotal = 2;
		snap.partial        = "com legendas em tempo real — ação, coração, Ñandú, Привет!";
		snap.lastActivity   = 9.5;
		snap.uiLanguage     = "pt";
		if( ci == 99 )
		{
			snap.status     = "A transferir modelo ggml-base.bin... 42%";
			snap.statusKind = 1;
		}
		double now = 10.0;
		Presenter pr;
		pr.InitGL();
		// first update at an earlier time so the older words are fully visible
		CaptionSnapshot first = snap;
		first.partial.clear();
		first.version = 1;
		pr.Update( first, c.vs, 5.0 );
		pr.Update( snap, c.vs, now - 0.5 );

		glClearColor( 0, 0, 0, 0 );
		glClear( GL_COLOR_BUFFER_BIT );
		pr.Render( c.vs, (float)W, (float)H, now );
		glReadPixels( 0, 0, W, H, GL_RGBA, GL_UNSIGNED_BYTE, px.data() );
		GLenum err = glGetError();
		if( err != GL_NO_ERROR )
			printf( "GL error 0x%x in case %zu\n", err, ci );

		if( outDir )
		{
			std::vector< unsigned char > rgba( (size_t)W * H * 4 );
			for( int y = 0; y < H; ++y )
				for( int x = 0; x < W; ++x )
				{
					const unsigned char* s = &px[ ( (size_t)( H - 1 - y ) * W + x ) * 4 ];
					unsigned char* d       = &rgba[ ( (size_t)y * W + x ) * 4 ];
					float a                = s[ 3 ] / 255.0f;
					for( int k = 0; k < 3; ++k )
						d[ k ] = a > 0.0f ? (unsigned char)std::min( 255.0f, s[ k ] / a ) : 0;
					d[ 3 ] = s[ 3 ];
				}
			char name[ 512 ];
			snprintf( name, sizeof( name ), "%s/case_%02zu.png", outDir, ci );
			stbi_write_png( name, W, H, 4, rgba.data(), W * 4 );
		}
		int cx = (int)( ci % cols ), cy = (int)( ci / cols );
		for( int y = 0; y < H; ++y )
			for( int x = 0; x < W; ++x )
			{
				const unsigned char* s = &px[ ( (size_t)( H - 1 - y ) * W + x ) * 4 ];
				// background: blue-ish gradient + checker so transparency is visible
				float bg[ 3 ] = { 30.0f + 60.0f * x / W, 60.0f + 80.0f * y / H, 110.0f };
				if( ( ( x / 24 ) + ( y / 24 ) ) % 2 )
					bg[ 0 ] += 15, bg[ 1 ] += 15, bg[ 2 ] += 15;
				float a  = s[ 3 ] / 255.0f;
				size_t o = ( ( (size_t)( cy * H + y ) * ( W * cols ) ) + cx * W + x ) * 3;
				for( int k = 0; k < 3; ++k )
				{
					float v    = s[ k ] + bg[ k ] * ( 1.0f - a );// premultiplied over
					sheet[ o + k ] = (unsigned char)std::min( 255.0f, v );
				}
				if( x == 0 || y == 0 )
					sheet[ o ] = sheet[ o + 1 ] = sheet[ o + 2 ] = 0;
			}
		pr.ReleaseGL();
		printf( "rendered case %zu: %s\n", ci, c.label );
	}
	stbi_write_png( outPath, W * cols, H * rows, 3, sheet.data(), W * cols * 3 );
	printf( "wrote %s\n", outPath );
	return 0;
}
