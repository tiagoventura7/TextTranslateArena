// TextTranslateArena - FFGL source plugin for Resolume Arena / Avenue
// MIT License - (c) 2026 Tiago Ventura
#pragma once
#include <FFGLSDK.h>
#include <memory>
#include <string>

#include "Presenter.h"
#include "../engine/SpeechEngine.h"

class TextTranslate : public CFFGLPlugin
{
public:
	TextTranslate();
	~TextTranslate() override;

	FFResult InitGL( const FFGLViewportStruct* vp ) override;
	FFResult ProcessOpenGL( ProcessOpenGLStruct* pGL ) override;
	FFResult DeInitGL() override;

	FFResult SetFloatParameter( unsigned int index, float value ) override;
	float GetFloatParameter( unsigned int index ) override;
	FFResult SetTextParameter( unsigned int index, const char* value ) override;
	char* GetTextParameter( unsigned int index ) override;

private:
	void ApplyStylePreset( int style, bool raiseEvents );
	tta::EngineConfig BuildEngineConfig() const;

	std::unique_ptr< tta::SpeechEngine > engine;
	tta::Presenter presenter;
	tta::VisualSettings vs;

	// raw (normalised) parameter values
	float values[ 64 ] = {};
	std::string glossary;
	std::string modelFile;
	std::string fontFile;
	std::string textBuf;
	bool engineDirty  = true;
	bool clearPending = false;
	int currentStyle  = 0;
};
