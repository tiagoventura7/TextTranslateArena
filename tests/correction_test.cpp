// Unit tests for the context-aware text correction.
#include "TextUtils.h"
#include <cstdio>
#include <string>

using namespace tta;

static int failures = 0;
static void Check( const std::string& name, const std::string& got, const std::string& want )
{
	bool ok = got == want;
	if( !ok )
		failures++;
	printf( "%s %-28s -> \"%s\"%s\n", ok ? "PASS" : "FAIL", name.c_str(), got.c_str(), ok ? "" : ( "  (want \"" + want + "\")" ).c_str() );
}

int main()
{
	TextCorrector c;
	c.SetGlossary( "Resolume; Tiago Ventura; arena=Arena; vj => VJ" );

	Check( "fuzzy single word", c.ApplyGlossary( "abre o resolum agora" ), "abre o Resolume agora" );
	Check( "fuzzy w/ punctuation", c.ApplyGlossary( "Olá, Rezolume." ), "Olá, Resolume." );
	Check( "fuzzy two words", c.ApplyGlossary( "obrigado tiago bentura!" ), "obrigado Tiago Ventura!" );
	Check( "explicit replacement", c.ApplyGlossary( "a arena e o vj" ), "a Arena e o VJ" );
	Check( "no false positive", c.ApplyGlossary( "o resumo do dia" ), "o resumo do dia" );

	Check( "remove annotations", c.CleanSegment( " [Música] Bom dia a todos ", "pt" ), "Bom dia a todos" );
	Check( "hallucination", c.CleanSegment( "Legendas pela comunidade Amara.org", "pt" ), "" );
	Check( "repetition loop", c.CleanSegment( "sim sim sim sim sim", "pt" ), "sim sim" );
	Check( "phrase loop", c.CleanSegment( "vamos lá vamos lá vamos lá", "pt" ), "vamos lá" );
	Check( "space before punct", c.CleanSegment( "olá , tudo bem ?", "pt" ), "olá, tudo bem?" );

	Check( "case start", TextCorrector::FixCase( "olá. tudo bem? sim", true, "pt" ), "Olá. Tudo bem? Sim" );
	Check( "case continue", TextCorrector::FixCase( "e depois", false, "pt" ), "e depois" );
	Check( "case accented", TextCorrector::FixCase( "école", true, "fr" ), "École" );
	Check( "english I", TextCorrector::FixCase( "i think i'm ready", true, "en" ), "I think I'm ready" );
	Check( "cyrillic", TextCorrector::FixCase( "привет. как дела", true, "ru" ), "Привет. Как дела" );

	Check( "overlap", TextCorrector::RemoveOverlap( "nós vamos começar o concerto", "começar o concerto agora mesmo" ), "agora mesmo" );
	Check( "no overlap", TextCorrector::RemoveOverlap( "bom dia", "boa tarde" ), "boa tarde" );
	Check( "upper utf8", ToUpperUtf8( "ação çà ü" ), "AÇÃO ÇÀ Ü" );
	Check( "glossary prompt", c.GlossaryPrompt(), "Tiago Ventura, Resolume, Arena, VJ." );

	printf( "\n%d failure(s)\n", failures );
	return failures ? 1 : 0;
}
