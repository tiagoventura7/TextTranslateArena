// TextTranslateArena - UTF-8 helpers and context-aware text correction
// MIT License - (c) 2026 Tiago Ventura
#include "TextUtils.h"
#include <algorithm>
#include <cstdlib>
#include <cstring>

namespace tta
{
// ============================================================================
// UTF-8
// ============================================================================
std::u32string Utf8ToU32( const std::string& s )
{
	std::u32string out;
	out.reserve( s.size() );
	size_t i = 0;
	while( i < s.size() )
	{
		unsigned char c = (unsigned char)s[ i ];
		char32_t cp     = 0;
		int extra       = 0;
		if( c < 0x80 )
		{
			cp = c;
		}
		else if( ( c & 0xE0 ) == 0xC0 )
		{
			cp    = c & 0x1F;
			extra = 1;
		}
		else if( ( c & 0xF0 ) == 0xE0 )
		{
			cp    = c & 0x0F;
			extra = 2;
		}
		else if( ( c & 0xF8 ) == 0xF0 )
		{
			cp    = c & 0x07;
			extra = 3;
		}
		else
		{
			++i;// invalid lead byte, skip
			continue;
		}
		bool ok = true;
		for( int k = 1; k <= extra; ++k )
		{
			if( i + k >= s.size() )
			{
				ok = false;
				break;
			}
			unsigned char cc = (unsigned char)s[ i + k ];
			if( ( cc & 0xC0 ) != 0x80 )
			{
				ok = false;
				break;
			}
			cp = ( cp << 6 ) | ( cc & 0x3F );
		}
		if( !ok )
		{
			++i;
			continue;
		}
		out.push_back( cp );
		i += extra + 1;
	}
	return out;
}

void AppendUtf8( std::string& out, char32_t cp )
{
	if( cp < 0x80 )
		out.push_back( (char)cp );
	else if( cp < 0x800 )
	{
		out.push_back( (char)( 0xC0 | ( cp >> 6 ) ) );
		out.push_back( (char)( 0x80 | ( cp & 0x3F ) ) );
	}
	else if( cp < 0x10000 )
	{
		out.push_back( (char)( 0xE0 | ( cp >> 12 ) ) );
		out.push_back( (char)( 0x80 | ( ( cp >> 6 ) & 0x3F ) ) );
		out.push_back( (char)( 0x80 | ( cp & 0x3F ) ) );
	}
	else
	{
		out.push_back( (char)( 0xF0 | ( cp >> 18 ) ) );
		out.push_back( (char)( 0x80 | ( ( cp >> 12 ) & 0x3F ) ) );
		out.push_back( (char)( 0x80 | ( ( cp >> 6 ) & 0x3F ) ) );
		out.push_back( (char)( 0x80 | ( cp & 0x3F ) ) );
	}
}

std::string U32ToUtf8( const std::u32string& s )
{
	std::string out;
	out.reserve( s.size() );
	for( char32_t c : s )
		AppendUtf8( out, c );
	return out;
}

char32_t ToLowerCp( char32_t c )
{
	if( c >= 'A' && c <= 'Z' )
		return c + 32;
	if( ( c >= 0xC0 && c <= 0xDE ) && c != 0xD7 )
		return c + 32;
	if( c >= 0x100 && c <= 0x17F )
	{
		// Latin Extended-A: mostly even=upper, odd=lower (with a few exceptions we ignore)
		if( ( c >= 0x139 && c <= 0x148 ) || ( c >= 0x179 && c <= 0x17E ) )
			return ( c % 2 == 1 ) ? c + 1 : c;
		return ( c % 2 == 0 ) ? c + 1 : c;
	}
	if( c >= 0x410 && c <= 0x42F )
		return c + 32;// Cyrillic А-Я
	if( c >= 0x400 && c <= 0x40F )
		return c + 80;// Ѐ-Џ
	return c;
}

char32_t ToUpperCp( char32_t c )
{
	if( c >= 'a' && c <= 'z' )
		return c - 32;
	if( ( c >= 0xE0 && c <= 0xFE ) && c != 0xF7 )
		return c - 32;
	if( c >= 0x100 && c <= 0x17F )
	{
		if( ( c >= 0x139 && c <= 0x148 ) || ( c >= 0x179 && c <= 0x17E ) )
			return ( c % 2 == 0 ) ? c - 1 : c;
		return ( c % 2 == 1 ) ? c - 1 : c;
	}
	if( c >= 0x430 && c <= 0x44F )
		return c - 32;
	if( c >= 0x450 && c <= 0x45F )
		return c - 80;
	return c;
}

bool IsLetterCp( char32_t c )
{
	if( ( c >= 'a' && c <= 'z' ) || ( c >= 'A' && c <= 'Z' ) )
		return true;
	if( c >= 0xC0 && c <= 0x24F && c != 0xD7 && c != 0xF7 )
		return true;
	if( c >= 0x370 && c <= 0x52F )
		return true;// Greek + Cyrillic
	if( c >= 0x3040 )
		return true;// CJK etc.: treat as letters
	return false;
}

std::string ToLowerUtf8( const std::string& s )
{
	std::u32string u = Utf8ToU32( s );
	for( auto& c : u )
		c = ToLowerCp( c );
	return U32ToUtf8( u );
}

std::string ToUpperUtf8( const std::string& s )
{
	std::u32string u = Utf8ToU32( s );
	for( auto& c : u )
		c = ToUpperCp( c );
	return U32ToUtf8( u );
}

static bool IsSpace( char c )
{
	return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

std::string Trim( const std::string& s )
{
	size_t a = 0, b = s.size();
	while( a < b && IsSpace( s[ a ] ) )
		++a;
	while( b > a && IsSpace( s[ b - 1 ] ) )
		--b;
	return s.substr( a, b - a );
}

std::vector< std::string > SplitWords( const std::string& s )
{
	std::vector< std::string > out;
	std::string cur;
	for( char c : s )
	{
		if( IsSpace( c ) )
		{
			if( !cur.empty() )
				out.push_back( cur ), cur.clear();
		}
		else
			cur.push_back( c );
	}
	if( !cur.empty() )
		out.push_back( cur );
	return out;
}

std::string JoinWords( const std::vector< std::string >& w, size_t from, size_t to )
{
	std::string out;
	to = std::min( to, w.size() );
	for( size_t i = from; i < to; ++i )
	{
		if( !out.empty() )
			out.push_back( ' ' );
		out += w[ i ];
	}
	return out;
}

int EditDistance( const std::u32string& a, const std::u32string& b, int maxDist )
{
	const int n = (int)a.size(), m = (int)b.size();
	if( std::abs( n - m ) > maxDist )
		return maxDist + 1;
	std::vector< int > prev( m + 1 ), cur( m + 1 );
	for( int j = 0; j <= m; ++j )
		prev[ j ] = j;
	for( int i = 1; i <= n; ++i )
	{
		cur[ 0 ]   = i;
		int rowMin = cur[ 0 ];
		for( int j = 1; j <= m; ++j )
		{
			int cost = ( a[ i - 1 ] == b[ j - 1 ] ) ? 0 : 1;
			cur[ j ] = std::min( { prev[ j ] + 1, cur[ j - 1 ] + 1, prev[ j - 1 ] + cost } );
			rowMin   = std::min( rowMin, cur[ j ] );
		}
		if( rowMin > maxDist )
			return maxDist + 1;
		std::swap( prev, cur );
	}
	return prev[ m ];
}

// ============================================================================
// Word helpers: split a token into leading punctuation, core, trailing punctuation
// ============================================================================
namespace
{
struct TokenParts
{
	std::u32string pre, core, post;
};

TokenParts SplitToken( const std::u32string& tok )
{
	TokenParts p;
	size_t a = 0, b = tok.size();
	auto isWordCh = []( char32_t c ) { return IsLetterCp( c ) || ( c >= '0' && c <= '9' ) || c == '\'' || c == 0x2019 || c == '-'; };
	while( a < b && !isWordCh( tok[ a ] ) )
		++a;
	while( b > a && !isWordCh( tok[ b - 1 ] ) )
		--b;
	p.pre  = tok.substr( 0, a );
	p.core = tok.substr( a, b - a );
	p.post = tok.substr( b );
	return p;
}

std::u32string Lower( std::u32string s )
{
	for( auto& c : s )
		c = ToLowerCp( c );
	return s;
}

int FuzzyThreshold( size_t len )
{
	if( len < 4 )
		return 0;
	if( len < 7 )
		return 1;
	return 2;
}

// Known Whisper hallucinations on silence / noise (lower case, substring match).
const char* kHallucinations[] = {
	"amara.org",
	"legendas pela comunidade",
	"legendado por",
	"obrigado por assistir",
	"obrigada por assistir",
	"inscreva-se no canal",
	"thanks for watching",
	"thank you for watching",
	"please subscribe",
	"subtitles by",
	"subtitled by",
	"transcription by castingwords",
	"gracias por ver",
	"subtítulos por",
	"subtítulos realizados por",
	"suscríbete",
	"sous-titres réalisés",
	"sous-titrage",
	"merci d'avoir regardé",
	"untertitel im auftrag",
	"untertitel der amara",
	"vielen dank fürs zuschauen",
	"sottotitoli creati",
	"sottotitoli a cura",
	"grazie per la visione",
	"ondertiteld door",
	"ondertiteling",
	"bedankt voor het kijken",
	"субтитры",
	"продолжение следует",
	"спасибо за просмотр",
	"редактор субтитров",
};
}// namespace

// ============================================================================
// TextCorrector
// ============================================================================
void TextCorrector::SetGlossary( const std::string& glossaryText )
{
	entries.clear();
	std::string cur;
	std::vector< std::string > items;
	for( char c : glossaryText )
	{
		if( c == ';' || c == ',' || c == '\n' || c == '\r' || c == '|' )
		{
			items.push_back( cur );
			cur.clear();
		}
		else
			cur.push_back( c );
	}
	items.push_back( cur );

	for( auto& rawItem : items )
	{
		std::string item = Trim( rawItem );
		if( item.empty() )
			continue;
		GlossaryEntry e;
		size_t eq = item.find( "=>" );
		size_t eqLen = 2;
		if( eq == std::string::npos )
		{
			eq    = item.find( '=' );
			eqLen = 1;
		}
		if( eq != std::string::npos )
		{
			e.from  = Trim( item.substr( 0, eq ) );
			e.to    = Trim( item.substr( eq + eqLen ) );
			e.fuzzy = false;
			if( e.from.empty() )
				continue;
		}
		else
		{
			e.from  = item;
			e.to    = item;
			e.fuzzy = true;
		}
		for( auto& w : SplitWords( e.from ) )
		{
			TokenParts tp = SplitToken( Utf8ToU32( w ) );
			if( !tp.core.empty() )
				e.fromWordsLower.push_back( Lower( tp.core ) );
		}
		if( e.fromWordsLower.empty() )
			continue;
		e.from = ToLowerUtf8( e.from );
		entries.push_back( std::move( e ) );
	}
	// Longer phrases first so they win over shorter overlapping ones.
	std::stable_sort( entries.begin(), entries.end(), []( const GlossaryEntry& a, const GlossaryEntry& b ) {
		return a.fromWordsLower.size() > b.fromWordsLower.size();
	} );
}

std::string TextCorrector::GlossaryPrompt() const
{
	std::string out;
	for( auto& e : entries )
	{
		if( e.to.empty() )
			continue;
		if( !out.empty() )
			out += ", ";
		out += e.to;
	}
	if( !out.empty() )
		out += ".";
	return out;
}

std::string TextCorrector::ApplyGlossary( const std::string& text ) const
{
	if( entries.empty() )
		return text;
	std::vector< std::string > words = SplitWords( text );
	std::vector< TokenParts > parts;
	parts.reserve( words.size() );
	for( auto& w : words )
		parts.push_back( SplitToken( Utf8ToU32( w ) ) );

	std::vector< std::string > out;
	size_t i = 0;
	while( i < words.size() )
	{
		bool matched = false;
		for( auto& e : entries )
		{
			const size_t n = e.fromWordsLower.size();
			if( i + n > words.size() )
				continue;
			// Build lowered core of the window
			std::u32string joined, target;
			bool emptyCore = false;
			for( size_t k = 0; k < n; ++k )
			{
				if( parts[ i + k ].core.empty() )
				{
					emptyCore = true;
					break;
				}
				if( k )
					joined.push_back( U' ' ), target.push_back( U' ' );
				joined += Lower( parts[ i + k ].core );
				target += e.fromWordsLower[ k ];
			}
			if( emptyCore )
				continue;
			int thr  = e.fuzzy ? FuzzyThreshold( target.size() ) : 0;
			int dist = ( joined == target ) ? 0 : EditDistance( joined, target, thr );
			if( dist > thr )
				continue;
			// Don't "correct" a word to a glossary term if it differs in its first letter
			// and is short - too risky.
			if( dist > 0 && joined[ 0 ] != target[ 0 ] && target.size() < 8 )
				continue;
			std::string rep = U32ToUtf8( parts[ i ].pre ) + e.to + U32ToUtf8( parts[ i + n - 1 ].post );
			out.push_back( rep );
			i += n;
			matched = true;
			break;
		}
		if( !matched )
		{
			out.push_back( words[ i ] );
			++i;
		}
	}
	return JoinWords( out );
}

bool TextCorrector::IsHallucination( const std::string& text )
{
	std::string low = ToLowerUtf8( text );
	for( const char* h : kHallucinations )
		if( low.find( h ) != std::string::npos )
			return true;
	return false;
}

std::string TextCorrector::CleanSegment( const std::string& text, const std::string& lang ) const
{
	(void)lang;
	// 1) remove [..] (..) *..* and music symbols
	std::u32string u = Utf8ToU32( text );
	std::u32string r;
	int depthSq = 0, depthPar = 0;
	for( char32_t c : u )
	{
		if( c == U'[' )
		{
			++depthSq;
			continue;
		}
		if( c == U']' )
		{
			if( depthSq )
				--depthSq;
			continue;
		}
		if( c == U'(' )
		{
			++depthPar;
			continue;
		}
		if( c == U')' )
		{
			if( depthPar )
				--depthPar;
			continue;
		}
		if( depthSq || depthPar )
			continue;
		if( c == 0x266A || c == 0x266B || c == 0x266C || c == U'*' || c == U'♩' )
			continue;
		r.push_back( c );
	}
	std::string s = Trim( U32ToUtf8( r ) );
	if( s.empty() )
		return s;

	// 2) hallucinations
	if( IsHallucination( s ) )
		return std::string();

	// 3) collapse repetition loops ("a b a b a b a b" or "word word word word")
	std::vector< std::string > w = SplitWords( s );
	for( size_t n = 1; n <= 6; ++n )
	{
		std::vector< std::string > res;
		size_t i = 0;
		while( i < w.size() )
		{
			res.push_back( w[ i ] );
			// count how many times the n-gram ending at res.back() repeats immediately
			if( res.size() >= 2 * n )
			{
				bool same = true;
				for( size_t k = 0; k < n; ++k )
					if( ToLowerUtf8( res[ res.size() - 1 - k ] ) != ToLowerUtf8( res[ res.size() - 1 - n - k ] ) )
					{
						same = false;
						break;
					}
				// allow one legit repetition ("very very") only for n==1, drop the third
				if( same )
				{
					bool third = res.size() >= 3 * n;
					if( third )
					{
						for( size_t k = 0; k < n; ++k )
							if( ToLowerUtf8( res[ res.size() - 1 - k ] ) != ToLowerUtf8( res[ res.size() - 1 - 2 * n - k ] ) )
							{
								third = false;
								break;
							}
					}
					if( n > 1 || third )
						res.resize( res.size() - n );
				}
			}
			++i;
		}
		w.swap( res );
	}
	s = JoinWords( w );

	// 4) spacing before punctuation (" ," -> ",")
	std::string t;
	for( size_t i = 0; i < s.size(); ++i )
	{
		if( s[ i ] == ' ' && i + 1 < s.size() && std::strchr( ",.;:!?%", s[ i + 1 ] ) && !( lang == "fr" && std::strchr( ";:!?", s[ i + 1 ] ) ) )
			continue;
		t.push_back( s[ i ] );
	}
	// 5) glossary
	return ApplyGlossary( Trim( t ) );
}

bool TextCorrector::EndsSentence( const std::string& text )
{
	std::string t = Trim( text );
	while( !t.empty() && ( t.back() == '"' || t.back() == '\'' || t.back() == ')' ) )
		t.pop_back();
	if( t.empty() )
		return true;
	char c = t.back();
	if( c == '.' || c == '!' || c == '?' )
		return true;
	// "…" U+2026
	if( t.size() >= 3 && (unsigned char)t[ t.size() - 3 ] == 0xE2 && (unsigned char)t[ t.size() - 2 ] == 0x80 && (unsigned char)t[ t.size() - 1 ] == 0xA6 )
		return true;
	return false;
}

std::string TextCorrector::FixCase( const std::string& text, bool startOfSentence, const std::string& lang )
{
	std::u32string u = Utf8ToU32( text );
	bool capNext     = startOfSentence;
	for( size_t i = 0; i < u.size(); ++i )
	{
		char32_t c = u[ i ];
		if( IsLetterCp( c ) )
		{
			if( capNext )
				u[ i ] = ToUpperCp( c );
			capNext = false;
		}
		else if( c == U'.' || c == U'!' || c == U'?' || c == 0x2026 )
		{
			// don't treat "3.5" or "e.g." mid-word as sentence ends
			bool nextIsSpace = ( i + 1 >= u.size() ) || u[ i + 1 ] == U' ';
			if( nextIsSpace )
				capNext = true;
		}
		else if( c >= U'0' && c <= U'9' )
			capNext = false;
	}
	// English standalone "i" -> "I"
	if( lang == "en" )
	{
		for( size_t i = 0; i < u.size(); ++i )
		{
			if( u[ i ] == U'i' )
			{
				bool leftOk  = ( i == 0 ) || !IsLetterCp( u[ i - 1 ] );
				bool rightOk = ( i + 1 >= u.size() ) || u[ i + 1 ] == U' ' || u[ i + 1 ] == U'\'' || u[ i + 1 ] == 0x2019 || u[ i + 1 ] == U',' || u[ i + 1 ] == U'.' || u[ i + 1 ] == U'?' || u[ i + 1 ] == U'!';
				if( leftOk && rightOk )
					u[ i ] = U'I';
			}
		}
	}
	return U32ToUtf8( u );
}

std::string TextCorrector::RemoveOverlap( const std::string& prev, const std::string& next )
{
	std::vector< std::string > a = SplitWords( prev );
	std::vector< std::string > b = SplitWords( next );
	if( a.empty() || b.empty() )
		return next;
	auto norm = []( const std::string& w ) {
		TokenParts p = SplitToken( Utf8ToU32( w ) );
		return Lower( p.core );
	};
	size_t maxK = std::min( { a.size(), b.size(), (size_t)8 } );
	for( size_t k = maxK; k >= 2; --k )
	{
		bool same = true;
		for( size_t j = 0; j < k; ++j )
			if( norm( a[ a.size() - k + j ] ) != norm( b[ j ] ) )
			{
				same = false;
				break;
			}
		if( same )
			return JoinWords( b, k );
	}
	return next;
}

}// namespace tta
