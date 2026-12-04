cmake_minimum_required(VERSION 3.20)

if(APPLE AND NOT CMAKE_OSX_DEPLOYMENT_TARGET)
	set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "macOS deployment target")
endif()
if(MSVC)
	cmake_policy(SET CMP0091 NEW)
endif()

project(TextTranslateArena VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
	set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

option(TTA_BUILD_TESTS "Build Linux test tools (engine + offscreen render)" OFF)
set(TTA_WHISPER_DIR "" CACHE PATH "Use a local whisper.cpp checkout instead of downloading it")
set(TTA_WHISPER_TAG "v1.9.6" CACHE STRING "whisper.cpp git tag")

# ------------------------------------------------------------------------------
# whisper.cpp (static, no OpenMP so the plugin has no extra runtime deps)
# ------------------------------------------------------------------------------
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(WHISPER_BUILD_SERVER OFF CACHE BOOL "" FORCE)
set(WHISPER_ALL_WARNINGS OFF CACHE BOOL "" FORCE)
set(GGML_OPENMP OFF CACHE BOOL "" FORCE)
set(GGML_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GGML_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
if(NOT DEFINED GGML_NATIVE)
	set(GGML_NATIVE OFF CACHE BOOL "" FORCE)
endif()
if(APPLE)
	set(GGML_METAL ON CACHE BOOL "" FORCE)
	set(GGML_METAL_EMBED_LIBRARY ON CACHE BOOL "" FORCE)
	set(GGML_BLAS ON CACHE BOOL "" FORCE)
endif()

if(TTA_WHISPER_DIR)
	add_subdirectory(${TTA_WHISPER_DIR} whisper EXCLUDE_FROM_ALL)
else()
	if(POLICY CMP0169)
		cmake_policy(SET CMP0169 OLD)
	endif()
	include(FetchContent)
	FetchContent_Declare(whisper
		GIT_REPOSITORY https://github.com/ggml-org/whisper.cpp.git
		GIT_TAG ${TTA_WHISPER_TAG}
		GIT_SHALLOW TRUE)
	FetchContent_GetProperties(whisper)
	if(NOT whisper_POPULATED)
		FetchContent_Populate(whisper)
		add_subdirectory(${whisper_SOURCE_DIR} ${whisper_BINARY_DIR} EXCLUDE_FROM_ALL)
	endif()
endif()

# ------------------------------------------------------------------------------
# Embedded fonts (DejaVu, Bitstream Vera license)
# ------------------------------------------------------------------------------
include(cmake/EmbedFiles.cmake)
set(FONT_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/fonts)
embed_files(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/fonts.cpp
	FUNCTION GetEmbeddedFont
	FILES
		${FONT_DIR}/DejaVuSans.ttf
		${FONT_DIR}/DejaVuSans-Bold.ttf
		${FONT_DIR}/DejaVuSansCondensed-Bold.ttf
		${FONT_DIR}/DejaVuSerif.ttf
		${FONT_DIR}/DejaVuSansMono-Bold.ttf)

# ------------------------------------------------------------------------------
# Engine (no OpenGL)
# ------------------------------------------------------------------------------
add_library(tta_engine STATIC
	src/engine/TextUtils.cpp
	src/engine/AudioCapture.cpp
	src/engine/ModelManager.cpp
	src/engine/SpeechEngine.cpp)
target_include_directories(tta_engine PUBLIC src/engine third_party/miniaudio)
target_link_libraries(tta_engine PUBLIC whisper)
if(APPLE)
	target_link_libraries(tta_engine PUBLIC "-framework CoreAudio" "-framework AudioToolbox" "-framework CoreFoundation" "-framework AudioUnit")
elseif(WIN32)
	target_link_libraries(tta_engine PUBLIC ole32 shell32 winmm)
	target_compile_definitions(tta_engine PUBLIC NOMINMAX _CRT_SECURE_NO_WARNINGS)
else()
	find_package(Threads REQUIRED)
	target_link_libraries(tta_engine PUBLIC Threads::Threads ${CMAKE_DL_LIBS} m)
endif()

# ------------------------------------------------------------------------------
# FFGL plugin
# ------------------------------------------------------------------------------
set(FFGL_DIR ${CMAKE_CURRENT_SOURCE_DIR}/third_party/ffgl)
set(PLUGIN_SOURCES
	${FFGL_DIR}/FFGLSDK.cpp
	src/render/FontAtlas.cpp
	src/render/CaptionLayout.cpp
	src/render/TextRenderer.cpp
	src/plugin/Presenter.cpp
	src/plugin/TextTranslate.cpp
	${CMAKE_CURRENT_BINARY_DIR}/generated/fonts.cpp)

if(APPLE)
	add_library(TextTranslate MODULE ${PLUGIN_SOURCES})
	set_target_properties(TextTranslate PROPERTIES
		BUNDLE TRUE
		BUNDLE_EXTENSION bundle
		OUTPUT_NAME TextTranslate
		MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/resources/Info.plist.in
		MACOSX_BUNDLE_GUI_IDENTIFIER com.tiagoventura.texttranslatearena
		MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
		MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION})
	target_link_libraries(TextTranslate PRIVATE "-framework OpenGL" "-framework Cocoa")
	target_compile_definitions(TextTranslate PRIVATE GL_SILENCE_DEPRECATION)
elseif(WIN32)
	add_library(TextTranslate MODULE ${PLUGIN_SOURCES})
	target_include_directories(TextTranslate PRIVATE third_party/glew/include)
	target_compile_definitions(TextTranslate PRIVATE GLEW_STATIC)
	target_link_libraries(TextTranslate PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/third_party/glew/lib/Release/x64/glew32s.lib opengl32)
	target_compile_options(TextTranslate PRIVATE /utf-8 /bigobj)
	target_compile_options(tta_engine PRIVATE /utf-8)
else()
	find_package(GLEW REQUIRED)
	find_package(OpenGL REQUIRED)
	add_library(TextTranslate MODULE ${PLUGIN_SOURCES})
	target_link_libraries(TextTranslate PRIVATE GLEW::GLEW OpenGL::GL)
endif()
set_target_properties(TextTranslate PROPERTIES PREFIX "")
target_include_directories(TextTranslate PRIVATE ${FFGL_DIR} third_party/stb src)
target_compile_definitions(TextTranslate PRIVATE
	TTA_VERSION_MAJOR=${PROJECT_VERSION_MAJOR}
	TTA_VERSION_MINOR=${PROJECT_VERSION_MINOR})
target_link_libraries(TextTranslate PRIVATE tta_engine)

# ------------------------------------------------------------------------------
# Tests (Linux): engine on a WAV file, offscreen render to PNG
# ------------------------------------------------------------------------------
if(TTA_BUILD_TESTS)
	add_executable(engine_test tests/engine_test.cpp)
	target_link_libraries(engine_test PRIVATE tta_engine)

	add_executable(correction_test tests/correction_test.cpp)
	target_link_libraries(correction_test PRIVATE tta_engine)

	if(UNIX AND NOT APPLE)
		find_package(OpenGL REQUIRED COMPONENTS OpenGL EGL)
		add_executable(render_test tests/render_test.cpp
			src/render/FontAtlas.cpp
			src/render/CaptionLayout.cpp
			src/render/TextRenderer.cpp
			src/plugin/Presenter.cpp
			${CMAKE_CURRENT_BINARY_DIR}/generated/fonts.cpp)
		target_include_directories(render_test PRIVATE ${FFGL_DIR} third_party/stb src)
		target_link_libraries(render_test PRIVATE tta_engine GLEW::GLEW OpenGL::OpenGL OpenGL::EGL)
	endif()
endif()
