![TextTranslateArena](https://raw.githubusercontent.com/tiagoventura7/TextTranslateArena/main/docs/images/hero.jpg)

Primeira versão do **TextTranslateArena** — legendas em tempo real (voz → texto) para Resolume Arena/Avenue.

### Downloads
- **Windows x64**: `TextTranslateArena-Windows-x64.zip` → copiar `TextTranslate.dll` para `Documentos\Resolume Arena\Extra Effects\`
- **macOS universal (Apple Silicon + Intel)**: `TextTranslateArena-macOS-universal.zip` → copiar `TextTranslate.bundle` para `~/Documents/Resolume Arena/Extra Effects/`

### Estilos
![Estilos](https://raw.githubusercontent.com/tiagoventura7/TextTranslateArena/main/docs/images/styles.jpg)

### Posição, tamanho e modos
![Layouts](https://raw.githubusercontent.com/tiagoventura7/TextTranslateArena/main/docs/images/layouts.jpg)

### Funcionalidades
- Transcrição local com Whisper (sem cloud), 8 idiomas (PT, EN, ES, FR, DE, IT, NL, RU) + deteção automática
- Tradução opcional para inglês
- Correção em tempo real baseada no contexto (re-descodificação contínua, frases anteriores e glossário como contexto, correção aproximada de nomes próprios, filtro de alucinações)
- Posição, largura, tamanho, linhas, alinhamento e âncora ajustáveis
- 8 estilos (Classic, TV box, Cinema yellow, Soft shadow, Neon glow, Karaoke, Lower third, Minimal), 5 fontes + fonte própria
- Entrada de áudio selecionável; loopback do áudio do sistema no Windows
- Transferência automática do modelo na primeira utilização

Na primeira utilização o modelo (Base, 142 MB) é transferido para `Documentos/TextTranslateArena/models`.
