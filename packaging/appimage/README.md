# AppImage do Taiga (build não oficial para Linux)

## Gerar

Precisa de `podman` (ou `docker`, com `CONTAINER_ENGINE=docker`) e dos submódulos:

```sh
git submodule update --init
./packaging/appimage/build.sh
```

O resultado fica em `dist/Taiga-<commit>-x86_64.AppImage`. O nome termina em `-dirty` se houver
mudanças não commitadas.

O build roda inteiro dentro de um container AlmaLinux 9, com Qt 6.12.1 oficial (`aqtinstall`) e
GCC 16 (`gcc-toolset-16`). **Não gere o AppImage com o Qt do sistema:** no CachyOS as bibliotecas
são compiladas para Zen 4 e causariam `SIGILL` (instrução ilegal) em outras CPUs, e a glibc do
sistema é nova demais para outras distros.

## Requisitos para rodar

- Linux x86-64 com glibc 2.34 ou mais nova: Ubuntu 22.04+, Debian 12+, Linux Mint 21+, Fedora 35+,
  Arch etc. Testado com sucesso em Ubuntu 22.04, Debian 12, Fedora 45 e CachyOS (2026-12-08).
- CPU x86-64-v2 (qualquer Intel ou AMD de 2009 em diante).
- Não precisa de `libfuse2`: o runtime do AppImage já traz o FUSE embutido.

## Para quem vai usar

1. Baixe o arquivo, dê permissão de execução (`chmod +x Taiga-*.AppImage`) e abra.
2. Para o Taiga aparecer no menu de aplicativos, use um integrador de AppImage, como o
   [Gear Lever](https://flathub.org/apps/it.mijorus.gearlever).
3. O Taiga detecta os players via MPRIS:
   - **mpv** precisa do plugin `mpv-mpris` (pacote com esse nome no Arch, Fedora, Debian e
     Ubuntu).
   - Haruna, VLC e SMPlayer funcionam sem nada extra.
   - Navegadores (Firefox, Chrome, Brave, LibreWolf, Opera, Waterfox): ative a detecção de
     streaming nas configurações.
   - Players fora da lista do `players.anisthesia` (por exemplo Celluloid e Chromium) não são
     reconhecidos.
4. No GNOME, o ícone na bandeja precisa da extensão "AppIndicator and KStatusNotifierItem Support".
5. Os dados ficam em `~/.local/share/erengy/taiga/data`.

## Limitações conhecidas

- Os widgets (botões, abas, barras de rolagem) usam o estilo Fusion do Qt: dentro de um AppImage,
  o Qt não carrega os plugins de estilo do sistema (por exemplo o Breeze do KDE). O resto segue o
  sistema: modo claro/escuro (via xdg-desktop-portal), fontes e a barra de título, que no KDE é
  desenhada pelo KWin.
- Sem integração (passo 2), aparece no log um aviso `Failed to register with host portal`.
  Ele é inofensivo.
