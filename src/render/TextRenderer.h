// TextTranslateArena - OpenGL renderer for SDF captions (GL 4.1 core)
// MIT License - (c) 2026 Tiago Ventura
#pragma once
#include "CaptionLayout.h"
#include "GLInclude.h"
#include <vector>

namespace tta
{
enum class ShadowKind
{
	None,
	Hard, // offset, sharp
	Soft, // offset, blurred
	Glow  // centred, wide soft halo
};

struct RenderStyle
{
	float fillAlpha       = 1.0f;
	float outlinePx       = 0.0f;      // outline width in pixels
	float outlineColor[ 3 ] = { 0, 0, 0 };
	ShadowKind shadow     = ShadowKind::None;
	float shadowAmount    = 0.0f;      // 0..1 intensity
	float shadowColor[ 3 ] = { 0, 0, 0 };
	float shadowOffset[ 2 ] = { 0, 0 };// pixels (y up)
	float shadowSoftPx    = 4.0f;
	float boxColor[ 3 ]   = { 0, 0, 0 };
	float boxAlpha        = 0.0f;
	float boxRadiusPx     = 0.0f;
	float highlight[ 3 ]  = { 1, 0.85f, 0.1f };
	float globalAlpha     = 1.0f;
};

class TextRenderer
{
public:
	bool InitGL();
	void ReleaseGL();
	// Draws boxes + glyphs with premultiplied alpha blending into the bound framebuffer.
	void Draw( FontAtlas& atlas, const LayoutResult& layout, const RenderStyle& style, float viewportW, float viewportH );

private:
	void UploadAtlas( FontAtlas& atlas );
	GLuint textProg = 0, boxProg = 0;
	GLuint vao = 0, vbo = 0;
	GLuint boxVao = 0, boxVbo = 0;
	GLuint atlasTex = 0;
	uint64_t atlasGen = 0;
	std::vector< float > verts;
	std::vector< float > boxVerts;
};

}// namespace tta
