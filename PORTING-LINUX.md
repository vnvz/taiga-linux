# Port do Taiga 2 para Linux — plano

> **Escopo (decidido em 2026-12-07):** uso pessoal e de amigos. Não vamos mandar PR pro upstream.
> Quando o `erengy/taiga` tiver suporte oficial a Linux, trocamos pra versão dele. Por isso:
> nada de modificar submódulos em `deps/` (os amigos clonam o original), o build do Windows não
> precisa ser verificado, e o diff fica pequeno só pra facilitar puxar atualizações do upstream.

Estado do repositório analisado: commit `6d94369f` (Taiga 2.0.0, rewrite em Qt 6). O diagnóstico
abaixo é dessa época; caminhos de arquivo podem ter mudado.

**Rebase sobre o upstream (2026-12-08):** o trabalho foi reaplicado sobre o `v2` do upstream
(`80e0b3f6`, +111 commits: `src/` dividido em bibliotecas por pasta, `app/`, testes com Qt Test,
`detectMedia()` testável). Onde o upstream fez algo parecido, a nossa implementação prevaleceu:
- `detectMedia()` do upstream ficou, mas com o ID opaco (`PlayerWindow::id`) no lugar do
  `void* handle` e com a nossa ordem de prioridade; o upstream contribuiu com "pular players
  cuja mídia não resolve um episódio" e "o anterior só tem preferência se foi identificado".
- Dois consertos para os testes rodarem no Linux: os fontes de `app/` são compilados em cada
  teste de GUI (o GNU ld não volta numa biblioteca estática), e o caso de barra invertida do
  `scanner_test` só roda no Windows.
- Testes: 62/62 passando no Linux (GCC 16). `scripts/check.sh` só acusa achados que já existiam
  no upstream (`src/media/anime_list.hpp`, `src/track/media_player.hpp`).
- AppImage refeito e testado de novo (KDE Wayland, Ubuntu 22.04, Debian 12, Fedora 45).
- [ ] Repetir com conta real os testes de ponta a ponta (login, sincronização, "Now playing",
  atualização da lista): os marcados abaixo foram feitos antes do rebase.

## 1. Diagnóstico

O Taiga 2 já é **Qt 6 + C++23 + CMake** e o código novo (`src/`, fora de `src/v1/`) está
quase todo protegido com `#ifdef Q_OS_WINDOWS`. `src/v1/` é o código legado (Win32) e
**não entra no build** — só é lido como referência/compatibilidade de dados.

O que é específico de Windows hoje:

| Local | O que faz | Situação no Linux |
|---|---|---|
| `deps/anisthesia` (`win_*.cpp`) | Detecção de players: enumera janelas (HWND), lê arquivos abertos pelo processo (NtQuerySystemInformation), UI Automation para navegadores | **Não existe backend Linux.** É o trabalho principal do port. |
| `src/track/media.cpp` | `poll()` e `setPollingEnabled()` inteiros dentro de `#ifdef Q_OS_WINDOWS`; usa `anisthesia::win::Result` e `window.handle` para "grudar" no mesmo player; `GetForegroundWindow()` para foco | Compila, mas a detecção fica **desligada**. Precisa de uma abstração de plataforma. |
| `src/gui/platforms/windows.cpp` | Dark mode / Mica via DWM | Só Windows, já condicional. Nada a fazer. |
| `src/taiga/orange.cpp` | Easter egg com `::Beep()` | No-op no Linux. Baixa prioridade. |
| `src/gui/utils/theme.cpp` | Stylesheet custom só aplicado com Fusion no Windows | Decidir se o Linux usa estilo do sistema (padrão atual) ou Fusion + stylesheet. |
| `src/taiga/path.cpp` + `TAIGA_PORTABLE` (default **ON**) | Dados ficam em `<dir do executável>/data` | No Linux deve ser **OFF** por padrão → `QStandardPaths::AppDataLocation` (`~/.local/share/...`). |
| `src/resources/CMakeLists.txt` | `.rc`/`.manifest` só no Windows | Falta `.desktop`, ícone, AppStream e regras `install()`. |
| `src/share/discord_ipc.cpp` | Já tem caminho Unix (`$XDG_RUNTIME_DIR/discord-ipc-N`) | Funciona; falta procurar também Discord Flatpak/Snap (`$XDG_RUNTIME_DIR/app/com.discordapp.Discord/`, `snap.discord/`). |

Coisas que **já são portáveis** e não precisam de trabalho: sync (AniList/Kitsu/MAL via
QtNetwork; login é por token/código colado, sem esquema de URL nem servidor local),
banco SQLite (QtSql), settings (QSettings com formato JSON próprio), tray
(`QSystemTrayIcon` → StatusNotifierItem no KDE; GNOME precisa da extensão AppIndicator),
anitomy, anime-relations, nstd, semaver, utf8proc.

## 2. Decisão central: como detectar o player no Linux

As três estratégias do anisthesia no Windows e seus equivalentes:

| Windows | Linux | Observações |
|---|---|---|
| `open_files` (handles do processo) | Ler `/proc/<pid>/fd/*` com `readlink` | Trivial, funciona em X11 **e** Wayland. Dá o caminho real do arquivo. Não enxerga processos dentro de Flatpak de forma útil (caminhos do sandbox / portal `/run/user/*/doc/...`). |
| `window_title` (`GetWindowText`) | X11: `_NET_CLIENT_LIST` + `_NET_WM_NAME` + `_NET_WM_PID` | **Não existe no Wayland** sem extensão de compositor (script KWin / extensão GNOME). Tratar como opcional. |
| `ui_automation` (navegadores) | **MPRIS** (D-Bus `org.mpris.MediaPlayer2.*`) | MPRIS é o caminho nativo do Linux: `xesam:url` (`file://...` para arquivos locais), `xesam:title`, `PlaybackStatus`, `Position`, `mpris:length`. Firefox e Chromium expõem MPRIS com o título da mídia/aba. |

**Recomendação: MPRIS como estratégia principal + `/proc` como complemento; X11 só como fallback opcional.**

- MPRIS cobre VLC, Haruna, Celluloid, SMPlayer, mpv (com o script `mpv-mpris`), Firefox,
  Chromium/Chrome, e funciona em Wayland e em Flatpak (com `--talk-name=org.mpris.MediaPlayer2.*`).
- Bônus: MPRIS preenche `Media::state` / `position` / `duration`, que hoje estão marcados
  como *"currently unused"* — dá pra atualizar a lista só depois de X% assistido com dado
  real em vez de cronômetro.
- `/proc/<pid>/fd` resolve players sem MPRIS e dá o caminho exato quando `xesam:url` não vem.
- Foco do player (`isPlayerFocused`): X11 via `_NET_ACTIVE_WINDOW`; Wayland não tem API
  genérica → manter o fallback atual (`return true`) e documentar.

### Onde colocar o código

~~Recomendado: fazer fork do `anisthesia`~~ — **descartado** pelo escopo acima: todo o código
Linux fica em `src/track/media_platform_linux.cpp`, e `deps/` fica intocado.

Texto original: **fazer fork do `anisthesia`** e adicionar um backend `anisthesia::linux`
espelhando `anisthesia::win` (`src/linux_*.cpp`, compilado só quando
`CMAKE_SYSTEM_NAME STREQUAL "Linux"`). Motivo: é a biblioteca feita exatamente pra isso,
o formato `players.anisthesia` já é a fonte de verdade da lista de players, e isso facilita
mandar upstream depois. Alternativa (código só dentro de `src/track/`) é mais rápida, mas
duplica o conceito e complica rebase.

Mudanças no anisthesia:

1. `Strategy` ganha `Mpris` (parser: `mpris`), e `Player` ganha um campo para nomes de
   serviço MPRIS (ex.: `mpris: vlc`, `^firefox.*`, `^chromium.*`).
2. `players.anisthesia`: entradas Linux (mpv, VLC, Haruna, Celluloid, SMPlayer, MPC-QT,
   Firefox, Chromium, Chrome, Brave). `executables` no Linux casa com `/proc/<pid>/comm`
   ou basename de `/proc/<pid>/exe`.
3. D-Bus: usar **QtDBus** é o mais simples (o projeto já é Qt), mas o anisthesia hoje não
   depende de Qt. Opções: (a) backend MPRIS via `sd-bus`/`libdbus` dentro do anisthesia;
   (b) anisthesia faz só `/proc` + X11 e o MPRIS fica no Taiga com QtDBus.
   → Recomendo **(b)** no começo pela velocidade; migrar para (a) se for mandar upstream.

Mudanças no Taiga (`src/track/media.cpp`):

1. Trocar `anisthesia::win::Result` / `void* currentWindowHandle_` por um resultado
   neutro de plataforma com um identificador opaco (HWND no Windows, nome do serviço
   MPRIS ou PID no Linux) usado para manter o mesmo player entre polls.
2. Tirar `setPollingEnabled()` do `#ifdef` e separar `poll()` em
   `platform::getResults()` por SO.
3. Adicionar `Qt6::DBus` ao `QtSetup.cmake` somente no Linux.

## 3. Fases

### Fase 0 — Compilar no Linux (detecção desligada)
- Dependências de build: `cmake` **e** `ninja` (pacman). Atenção: `ninja` no zsh era só
  um alias, o binário não estava instalado. GCC 16, Clang 23 e Qt 6.12 (com QtDBus) já estão.
- Configurar com `cmake --preset gcc-x64` / `clang-x64` e corrigir o que quebrar.
- Default `TAIGA_PORTABLE` = OFF fora do Windows.
- **Critério de pronto:** abre, faz login numa conta, sincroniza a lista.

**Status (2026-12-07):**
- [x] `gcc-x64-debug` compila sem nenhum erro e sem mudar código (166/166). Ficaram 120 warnings
  genéricos do GCC (`-Wswitch`, `-Wmissing-field-initializers`), nenhum específico do port.
- [x] `TAIGA_PORTABLE` agora vem OFF fora do Windows. Os dados vão para
  `~/.local/share/erengy/taiga/data`.
- [x] Abre e fica rodando (smoke test de 15 s, sem crash).
- [x] Login + sincronização com AniList testados manualmente com conta real.
- [x] Single-instance corrigido fora do Windows. Antes era `QSharedMemory` SysV mais o socket
  `/tmp/Taiga`: depois de um kill a próxima abertura falhava sem mensagem, lixo deixado por root
  travava de vez, e um socket velho fazia o `listen()` falhar sem checagem. Agora é um `QLockFile`
  (`staleLockTime` 0, stale só por PID) com o socket em `$XDG_RUNTIME_DIR`. Testado: segunda
  instância depois de 35 s, `kill -9`, SIGTERM.
- [x] Build com `clang-x64` (167/167, sem erros). clang-tidy limpo nos arquivos alterados.

### Fase 1 — Integração básica com o desktop

**Status (2026-12-08):**
- [x] `install()` (somente Linux) com `moe.taiga.Taiga.desktop`, ícone hicolor 256×256 e
  metainfo AppStream (os dois validados com `desktop-file-validate` e `appstreamcli`).
  `setDesktopFileName` liga a janela no Wayland ao `.desktop`. O utf8proc não instala mais
  os próprios arquivos.
- [x] Build Release testado.
- Discord Flatpak/Snap, tema e `orange.cpp`: adiados (o Discord está desligado nas
  configurações; no AppImage os widgets usam Fusion, mas claro/escuro, fontes e barra de título
  seguem o sistema — testado no KDE).
- `install()` + `taiga.desktop` + ícone hicolor + metainfo AppStream.
- Discord IPC: procurar sockets de Flatpak/Snap.
- Decidir tema (estilo do sistema vs. Fusion + stylesheet).
- `orange.cpp`: no-op ou som via QtMultimedia (opcional, não vale dependência nova).

### Fase 2 — Detecção via MPRIS

**Status (2026-12-07):**
- [x] Camada `track/media_platform.hpp` com implementações `_windows`, `_linux` e `_other`.
  `media.cpp` ficou sem `#ifdef`; o identificador opaco `currentPlayerId_` substitui o `HWND`.
- [x] Backend MPRIS (QtDBus, timeout de 500 ms por chamada). O player é casado com os
  `executables:` do `players.anisthesia` via PID dono do nome no barramento (`/proc/<pid>/exe`,
  `/proc/<pid>/comm`) ou pela primeira parte do nome MPRIS (Flatpak). Não precisou mudar o
  formato do `players.anisthesia`.
- [x] `duration`/`position` são inicializados no `parseMedia`: o `anisthesia::Media` os deixa
  sem inicializar (dava lixo de memória). A correção fica no nosso código, não no submódulo.
- [x] Testado com uma ferramenta de teste: Haruna e mpv + `mpv-mpris` (arquivo, Playing, duração e
  posição corretas) e Brave (título, Paused, duração desconhecida = 0). Quem está tocando vem antes
  de quem está pausado.
- [x] Escolha entre vários players (`detectMedia()` em `track/media.cpp`, com testes em
  `tests/track/media_test.cpp`): tocando > o player que já estava sendo seguido > arquivo local >
  ordem da plataforma. Antes, uma aba do YouTube pausada há horas
  "grudava" e o mpv tocando nunca era escolhido.
- [x] Teste de ponta a ponta na interface com conta real: o "Now playing" reconhece o episódio no
  mpv + `mpv-mpris`, mesmo com uma aba do YouTube aberta (2026-12-07).
- [x] A lista no AniList atualiza depois do `track.update.delay` (testado com conta real).
- O build do Windows não foi compilado depois da refatoração (fora do escopo).
- mpv só aparece com `mpv-mpris` instalado (ou depois da Fase 3, via `/proc`).

- Backend MPRIS com QtDBus: listar `org.mpris.MediaPlayer2.*`, ler `Metadata` e
  `PlaybackStatus`, casar com entradas do `players.anisthesia`.
- Converter para `anisthesia::Media` (`File` a partir de `xesam:url` `file://`, `Url` para
  http(s), `Title` a partir de `xesam:title`).
- **Critério de pronto:** assistir episódio no mpv+mpv-mpris, VLC e Haruna → "Now playing"
  reconhece e atualiza a lista.

### Fase 3 — `/proc` e X11
- `open_files` via `/proc/<pid>/fd` (no anisthesia).
- `window_title` + foco via X11/XCB, só quando `QGuiApplication::platformName() == "xcb"`.

### Fase 4 — Empacotamento e CI

**Decisão (2026-12-08): só AppImage.** Ver `packaging/appimage/README.md`.
- [x] Build em container AlmaLinux 9 (glibc 2.34) + `gcc-toolset-16` + Qt 6.12.1 oficial +
  linuxdeploy. Exige glibc 2.34 / GLIBCXX 3.4.29 e CPU x86-64-v2; não precisa de `libfuse2`.
- [x] `libssl.so.3` vai junto com o `libcrypto.so.3`, para formar um par (o sistema pode
  ter só OpenSSL 4).
- [x] Plugins de Wayland (`xdg-shell`, decorações, `wayland-egl`) copiados manualmente: o
  linuxdeploy-plugin-qt com tag não os conhece no Qt 6.12.
- [x] Testado: abre no KDE Wayland usando o Qt de dentro do AppImage e reconhece o player
  (testado pelo usuário, 2026-12-08). Em Ubuntu 22.04,
  Debian 12 e Fedora 45 (containers): sem bibliotecas faltando, abre (offscreen) e faz HTTPS
  para o anilist.co.
- O que importa é os amigos conseguirem instalar: PKGBUILD local (sem publicar no AUR, a menos
  que alguém queira) para quem usa Arch; AppImage ou Flatpak se algum amigo usar outra distro
  (Ubuntu não tem Qt 6.10 nos repositórios). Flatpak: MPRIS funciona, `/proc` de processos do host não.
- CI só se for útil para gerar esses pacotes.

### Fase 5 — Torrents (2026-12-08)

O recurso **não existe no v2 upstream em nenhuma plataforma** (só placeholders), então aqui ele
diverge do upstream. Escopo escolhido: o essencial do v1, sem o editor de filtros nem a
verificação automática. Quando o Eren fizer o dele, o nosso deve ser descartado em favor do
oficial.
- `base/rss.cpp`: parser de RSS 2.0 (com elementos de namespace, ex. `nyaa:size`).
- `track/torrent*`: itens do feed viram torrents (tamanho, seeders e magnet por fonte: nyaa.si,
  TokyoTosho, SubsPlease, AnimeTosho), reconhecimento com anitomy, "episódio novo" = anime
  em Watching com episódio depois do progresso, sem os já baixados e na resolução preferida.
  "Baixar episódios novos" pega um torrent por episódio (o com mais seeders) e ignora batches.
  Histórico dos baixados em `torrent_history.json` (até 1000 títulos).
- Entrega ao cliente: sem cliente configurado, `QDesktopServices` (xdg-open) com o magnet ou o
  `.torrent` salvo em `<dados>/torrents/`; com cliente, `QProcess::startDetached` com a pasta do
  anime para qBittorrent, transmission-remote, deluge-console e aria2c.
- GUI: página Torrents (busca pela caixa de busca, filtro "só episódios novos", menu de contexto),
  "Search for torrents" no menu do anime, e Configurações > Torrents / Downloads / Filters
  (montadas em código, sem mexer no `settings_dialog.ui`).
- [x] Testes: parser, fontes, reconhecimento, cliente, pastas, rede (FakeNetwork) e model da
  tabela. Testado contra o nyaa.si real (busca e download de um `.torrent`) e a tela renderizada
  offscreen com dados de teste.
- [ ] Testar com conta real: abrir no cliente de torrent de verdade (xdg-open e qBittorrent).

## 4. Riscos / perguntas em aberto
- **Upstream ativo:** o v2 está em desenvolvimento no `erengy/taiga`. Manter as mudanças
  pequenas e isoladas (arquivos `*_linux`, `#ifdef`) só para conseguir puxar as atualizações dele
  até a troca pela versão oficial.
- **Wayland:** sem título de janela nem foco genérico. MPRIS contorna quase tudo.
- **mpv** só tem MPRIS com o plugin `mpv-mpris`; sem ele, depende de `/proc` (funciona) +
  título (só X11).
- **Navegadores:** MPRIS dá título da mídia, nem sempre URL. O reconhecimento de streaming
  vai depender do parser de título, como hoje no Windows.
