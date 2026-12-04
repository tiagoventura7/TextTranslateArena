# TextTranslateArena

**Legendas em tempo real (voz → texto) para Resolume Arena / Avenue — Windows e macOS.**
*Live speech-to-text subtitles for Resolume Arena / Avenue — Windows & macOS. English below.*

Plugin FFGL do tipo *source* (fundo transparente) que ouve uma entrada de áudio, transcreve a fala com [Whisper](https://github.com/ggml-org/whisper.cpp) **localmente (sem cloud)** e desenha legendas no ecrã, com posição, tamanho e estilo configuráveis.

![TextTranslateArena](docs/images/hero.jpg)

## Funcionalidades

- **8 idiomas**: Português, English, Español, Français, Deutsch, Italiano, Nederlands, Русский, mais **deteção automática**.
- **Tradução para inglês** (opção *Output → Translate to English*), a partir de qualquer um dos idiomas.
- **Correção em tempo real baseada no contexto**:
  - o texto "ao vivo" é re-transcrito várias vezes por segundo: à medida que chega mais áudio (mais contexto), as palavras erradas são corrigidas no ecrã;
  - quando a pessoa faz uma pausa, a frase é finalizada com um descodificador mais preciso (beam search), usando as **frases anteriores** e o **glossário** como contexto;
  - **glossário** (parâmetro *Glossary*): nomes e termos próprios são corrigidos mesmo com erros de reconhecimento (ex.: `Resolume; Tiago Ventura` corrige "resolum", "Tiago Bentura"…) e substituições explícitas (`vj=VJ`);
  - filtro de "alucinações" típicas do Whisper ("Legendas pela comunidade Amara.org", "Obrigado por assistir"…), repetições em loop, maiúsculas no início das frases e pontuação.
- **Posição e tamanho**: Position X/Y, Width (largura da caixa de texto), Text size, Max lines (1–6), Align, Anchor, Line spacing. Também funciona com o Transform normal do Resolume.
- **8 estilos**: Classic (contorno), TV box, Cinema yellow, Soft shadow, Neon glow, Karaoke highlight, Lower third, Minimal — com cor do texto, cor do efeito, contorno, sombra/brilho e opacidade da caixa ajustáveis; 5 fontes incluídas + fonte própria (.ttf/.otf).
- Modo **Roll-up** (contínuo) ou **Phrase** (frase a frase), animação das palavras novas, hold/fade automático depois do silêncio, maiúsculas, *Preview text* para posicionar sem falar.
- Escolha da **entrada de áudio** (microfone, placa de som, mesa…) e, no Windows, **System audio (loopback)** para legendar o som que o próprio computador está a tocar.

## Estilos / Styles

![8 estilos](docs/images/styles.jpg)

## Posição, tamanho e modos / Position, size and modes

![Layouts](docs/images/layouts.jpg)

*Imagens geradas com o próprio motor de renderização do plugin (`render_test` + `tests/make_images.py`).*

## Instalação

1. Descarrega o zip da tua plataforma em [Releases](https://github.com/tiagoventura7/TextTranslateArena/releases).
2. Copia o plugin para a pasta de plugins FFGL do Resolume:
   - **Windows**: `TextTranslate.dll` → `Documentos\Resolume Arena\Extra Effects\`
   - **macOS**: `TextTranslate.bundle` → `~/Documents/Resolume Arena/Extra Effects/`
     (o plugin não é assinado pela Apple; se o macOS o bloquear: `xattr -dr com.apple.quarantine ~/Documents/Resolume\ Arena/Extra\ Effects/TextTranslate.bundle`)
3. Reinicia o Resolume. O plugin aparece em **Sources → TextTranslate**.
4. Na primeira utilização o modelo escolhido é **transferido automaticamente** (Base = 142 MB) para `Documentos/TextTranslateArena/models`. Sem internet, descarrega o ficheiro manualmente de <https://huggingface.co/ggerganov/whisper.cpp/tree/main> e coloca-o nessa pasta (ou escolhe *Model → Custom model file*).
5. No macOS, o Resolume tem de ter permissão de microfone (Definições do Sistema → Privacidade e segurança → Microfone).

## Parâmetros

| Grupo | Parâmetro | Descrição |
|---|---|---|
| Speech | Language | Idioma falado (ou Auto detect) |
| | Output | Mesmo idioma / Traduzir para inglês |
| | Model | Tiny (mais rápido) · **Base** (recomendado em CPU) · Small · Large v3 Turbo Q5 (melhor, ideal em Mac Apple Silicon) · Medium · Large v3 Turbo · ficheiro próprio |
| | Audio input | Dispositivo de entrada (ou loopback no Windows) |
| | Input gain / Sensitivity | Ganho de entrada e sensibilidade da deteção de voz |
| | Live refresh | De quanto em quanto tempo o texto ao vivo é atualizado (0,3–2 s) |
| | Quality | Fast / Balanced / Accurate (qualidade da frase final) |
| | Context correct | Usa frases anteriores + glossário como contexto |
| | Glossary | Termos separados por `;` — `Nome Próprio; errado=certo` |
| | Pause / Clear | Pausa a escuta / limpa o ecrã |
| Layout | Position X/Y, Width, Text size, Max lines, Align, Anchor, Line spacing | Posicionamento e dimensão |
| | Display mode | Roll-up (contínuo) ou Phrase (pop-on) |
| | Hold time / Fade time | Tempo que o texto fica depois de silêncio (máximo = sempre) e duração do fade |
| Style | Style, Font, Font file | Estilo pré-definido e tipo de letra |
| | Text RGBA, Effect RGB | Cor do texto e cor do efeito (contorno / sombra / brilho / caixa / destaque) |
| | Outline, Shadow / Glow, Box opacity | Intensidade dos efeitos |
| | Uppercase, Show live text, Animate words, Show status, Preview text | Opções |

## Desempenho

O reconhecimento corre no CPU (Windows) ou com aceleração Metal (macOS). Recomendações: **Base** num PC/Mac Intel normal, **Small** num CPU recente de 8+ núcleos, **Large v3 Turbo Q5** em Apple Silicon. Se o texto ao vivo ficar atrasado, aumenta *Live refresh* ou usa *Quality → Fast* / um modelo menor.

## Compilar

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release --target TextTranslate
```
Dependências incluídas/obtidas automaticamente: FFGL SDK, whisper.cpp (v1.9.6), miniaudio, stb_truetype, fontes DejaVu. Testes (Linux): `-DTTA_BUILD_TESTS=ON` gera `correction_test`, `engine_test` e `render_test`.

---

## English

TextTranslateArena is an FFGL **source** plugin for Resolume that listens to an audio input, transcribes speech **locally** with Whisper and renders styled subtitles with a transparent background.

- **8 languages** (PT, EN, ES, FR, DE, IT, NL, RU) + auto-detect, optional **translation to English**.
- **Real-time context-based correction**: the live line is re-decoded as more audio arrives and corrected on screen; finished phrases are re-decoded with beam search using the previous sentences and your **glossary** as context; glossary terms are fixed even when mis-recognised (fuzzy matching); Whisper hallucinations, loops, casing and punctuation are cleaned.
- Free **position / size** (X, Y, width, text size, max lines, alignment, anchor, line spacing), **8 styles**, 5 bundled fonts + custom font, roll-up or pop-on modes, word animation, auto hold/fade.
- Any audio input device; on Windows also **system audio loopback**.

**Install**: copy `TextTranslate.dll` (Windows) or `TextTranslate.bundle` (macOS) to `Documents/Resolume Arena/Extra Effects/`, restart Resolume and add *Sources → TextTranslate*. The selected Whisper model is downloaded automatically on first use to `Documents/TextTranslateArena/models` (or place it there manually).

## Licença / License

MIT © 2026 Tiago Ventura. Terceiros: whisper.cpp (MIT), FFGL SDK (ver `third_party/ffgl/LICENSE.md`), miniaudio (MIT-0/Public domain), stb (MIT/Public domain), DejaVu fonts (Bitstream Vera license). Modelos Whisper © OpenAI (MIT).
