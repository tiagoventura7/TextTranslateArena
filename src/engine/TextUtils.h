// TextTranslateArena - UTF-8 helpers and context-aware text correction
// MIT License - (c) 2026 Tiago Ventura
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace tta
{
// ---- UTF-8 ---------------------------------------------------------------
std::u32string Utf8ToU32( const std::string& s );
std::string U32ToUtf8( const std::u32string& s );
void AppendUtf8( std::string& out, char32_t cp );

char32_t ToLowerCp( char32_t c );
char32_t ToUpperCp( char32_t c );
bool IsLetterCp( char32_t c );
std::string ToLowerUtf8( const std::string& s );
std::string ToUpperUtf8( const std::string& s );

std::string Trim( const std::string& s );
std::vector< std::string > SplitWords( const std::string& s );// split on whitespace
std::string JoinWords( const std::vector< std::string >& w, size_t from = 0, size_t to = (size_t)-1 );

// ---- Correction ----------------------------------------------------------
// A glossary is a list of user supplied entries separated by ';' ',' or new lines.
//   "Resolume"           -> canonical term. Near misses ("resolum", "Rezolume") are corrected to it.
//   "arena=Arena"        -> explicit replacement (whole word / phrase, case-insensitive).
struct GlossaryEntry
{
	std::string from;          // lowercased search phrase (explicit replacements)
	std::string to;            // replacement / canonical spelling
	std::vector< std::u32string > fromWordsLower; // words of the phrase (lower case, codepoints)
	bool fuzzy = false;        // canonical terms are matched fuzzily
};

class TextCorrector
{
public:
	void SetGlossary( const std::string& glossaryText );
	const std::vector< GlossaryEntry >& Entries() const { return entries; }

	// Builds a short natural sentence listing glossary terms (used as decoder prompt).
	std::string GlossaryPrompt() const;

	// Cleans whisper output: removes non-speech annotations, known hallucinations,
	// repetition loops; applies glossary; fixes spacing.
	std::string CleanSegment( const std::string& text, const std::string& lang ) const;

	// Applies glossary corrections (explicit + fuzzy).
	std::string ApplyGlossary( const std::string& text ) const;

	// Capitalises sentence starts, given whether the previous text ended a sentence.
	static std::string FixCase( const std::string& text, bool startOfSentence, const std::string& lang );

	// Removes words at the beginning of `next` that repeat the end of `prev` (overlap after trimming).
	static std::string RemoveOverlap( const std::string& prev, const std::string& next );

	static bool EndsSentence( const std::string& text );
	static bool IsHallucination( const std::string& text );

private:
	std::vector< GlossaryEntry > entries;
};

int EditDistance( const std::u32string& a, const std::u32string& b, int maxDist );

}// namespace tta
