<div align="center">

# nacho-recomp

### Doritos Crash Course · Xbox 360 → PC

[![Licença: GPL v3](https://img.shields.io/badge/licen%C3%A7a-GPL--3.0-29e3ff?style=for-the-badge)](LICENSE)
[![ReXGlue](https://img.shields.io/badge/ReXGlue-v0.13.0-ff7a18?style=for-the-badge)](https://github.com/rexglue/rexglue-sdk)
![Plataforma](https://img.shields.io/badge/plataforma-Windows-c03cff?style=for-the-badge)
![Status](https://img.shields.io/badge/status-jog%C3%A1vel-3ddc84?style=for-the-badge)

[English](README.md) · **Português**

*Doritos Crash Course (Xbox 360 / XBLA, 2010) recompilado estaticamente para rodar nativo no PC, com avatares.*

</div>

---

## Sumário

- [Sobre](#sobre)
- [Recursos](#recursos)
- [Como os avatares funcionam](#como-os-avatares-funcionam)
- [Como usar](#como-usar)
- [Estrutura](#estrutura)
- [Ferramentas](#ferramentas)
- [Roadmap](#roadmap)
- [Créditos](#créditos)
- [Licença](#licença)

## Sobre

O **nacho-recomp** é um port nativo para PC do *Doritos Crash Course*, o jogo gratuito de pista de obstáculos da
Xbox Live Arcade em que você joga com o seu próprio Avatar do Xbox. O código PowerPC do jogo é traduzido para C++
antes da execução, com o [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk), e compilado num executável
x86-64 comum. Não tem emulador nem JIT: o runtime do ReXGlue fornece o kernel, o XAM, a GPU, o áudio e o input
do Xbox 360 em cima do PC.

O repositório não contém arquivos do jogo. Você usa a sua própria cópia.

## Recursos

- 🔺 **Build nativo**: 26.011 funções PowerPC traduzidas para C++, sem emulador
- 🧍 **Seu avatar do Xbox 360**: lido do seu perfil e montado com o pacote de avatar do próprio console
- 🎮 **Controles**: Xbox e PS4 via SDL3
- 🖥️ Renderização em **Direct3D 12 e Vulkan**, com escala de resolução
- 🛠️ **Kit de engenharia reversa**: extratores de STFS, XEX e `data.pak`, mapa RTTI com 632 classes da engine e
  script para o Ghidra

## Como os avatares funcionam

O jogo usa a biblioteca `XAVATAR` da Microsoft, que pede ao sistema do console o avatar do perfil logado. No PC,
o nacho-recomp responde a esses pedidos:

```mermaid
flowchart LR
    subgraph game ["Doritos Crash Course (recompilado)"]
        mgr["AVATARMODELMANAGER"] --> lib["Biblioteca XAVATAR<br/>(XDK, dentro do jogo)"]
    end
    lib -- "XamAvatar*" --> hooks["Hooks de avatar<br/>do nacho-recomp"]
    lib -- "LDI* (LZX)" --> hooks
    hooks --> manifest[("manifest.bin<br/>o avatar do seu perfil")]
    hooks --> pack[("AvatarAssetPack.toc<br/>1.282 peças + animações")]
    mgr --> pak[("data.pak<br/>animações de gameplay")]

    classDef code fill:#1a0d3d,stroke:#29e3ff,color:#ffffff
    classDef data fill:#2c1609,stroke:#ff7a18,color:#ffd0a0
    class mgr,lib,hooks code
    class manifest,pack,pak data
```

## Como usar

### Requisitos

- Windows 10/11 x64 com **Visual Studio 2026**: *Desenvolvimento para desktop com C++* e *Compilador C++ Clang
  para Windows* (Clang 20 ou mais novo)
- CMake 3.25+, Ninja, Git e Python 3
- O seu pacote XBLA do **Doritos Crash Course** (title ID `58410A71`)
- Para os avatares: a **atualização de sistema 17559** do Xbox 360 (versão USB) e o seu **perfil**, tirado do HD
  do console

### 1. Prepare o terminal

```powershell
. .\dev-shell.ps1
```

Ele carrega o shell de desenvolvedor do Visual Studio, coloca o Clang no PATH e tira dele o MSYS2/devkitPro/Cygwin.

### 2. Compile o ReXGlue SDK (uma vez)

```powershell
git clone --recursive --branch v0.13.0 https://github.com/rexglue/rexglue-sdk.git
cd rexglue-sdk
cmake --preset win-amd64
cmake --build out/build/win-amd64 --target install
cd ..
```

### 3. Extraia o jogo

```powershell
python tools\stfs_extract.py "<caminho do seu pacote 58410A71>" assets
```

### 4. Compile

```powershell
cmake --preset win-amd64
cmake --build --preset win-amd64-release
```

O build roda o `rexglue codegen` e depois compila todo o C++ gerado, então a primeira vez demora. Para iterar
mais rápido, configure com `-DREXGLUE_RECOMP_OPTIMIZATION=O1`.

### 5. Configure o seu avatar (opcional)

```powershell
python tools\prepare_avatar.py --pacote "<atualização>\$SystemUpdate\FFFE07DF00000002" --perfil "<perfil E000...>"
```

Isso gera `avatar/AvatarAssetPack.toc` e `avatar/manifest.bin`. Sem eles, os jogadores ganham avatares aleatórios.

### 6. Jogue

```powershell
out\build\win-amd64\Release\dcc.exe --title.game_root=assets
```

Opções úteis: `--gpu.driver=vulkan`, `--gpu.resolution_scale_x=2 --gpu.resolution_scale_y=2`,
`--log.level=debug`.

## Estrutura

```
nacho-recomp/
├── src/
│   ├── main.cpp            ponto de entrada do app
│   ├── dcc_hooks.cpp       hooks do jogo (REX_HOOK / REX_DETOUR)
│   └── avatar/             exports XamAvatar* e LDI* (adaptado do Kixenia)
├── thirdparty/mspack/      libmspack (decodificador LZX)
├── tools/                  extratores de STFS / XEX / pak, grafo de chamadas, prepare_avatar.py
├── re/                     mapa de classes do RTTI, lista de imports, script do Ghidra
├── docs/                   notas de engenharia reversa
├── dcc_manifest.toml       configuração do codegen (inclui uma jump table manual)
└── dev-shell.ps1           terminal de build do Windows
```

`assets/`, `avatar/`, `dumps/`, `rexglue-sdk/`, `generated/` e `out/` ficam só na sua máquina e são ignorados
pelo git.

## Ferramentas

| Script | O que faz |
|---|---|
| `tools/stfs_extract.py <pacote> <saída>` | Extrai pacotes STFS (CON / LIVE / PIRS) |
| `tools/xex_info.py default.xex` | Mostra os headers do XEX: seções, imports, bibliotecas do XDK, compressão |
| `tools/xex_unpack.py` + `tools/lzxdec.c` | Descriptografa e descomprime o XEX numa imagem de memória |
| `tools/pak_extract.py data.pak <saída> [--list]` | Extrai o `data.pak` do jogo (LZMA) |
| `tools/callgraph.py generated/default callers <func>` | Mostra quem chama uma função no C++ gerado |
| `tools/prepare_avatar.py` | Monta a pasta `avatar/` a partir da atualização do sistema e de um perfil |
| `re/ghidra_apply_rtti_names.py` | Nomeia as funções virtuais no Ghidra a partir do mapa RTTI |

## Roadmap

- [x] Recompilar, compilar e chegar nos menus
- [x] Gameplay com suporte a controle
- [x] Avatares do Xbox 360 a partir do perfil do jogador
- [ ] Seletor de perfil (gamertag, XUID e avatar por jogador; importar perfis do 360)
- [ ] Criador de avatar (catálogo do pacote do sistema, cores, altura e peso)
- [ ] Tela dividida com o avatar de cada controle
- [ ] Melhorias: resolução, widescreen, FPS
- [ ] Modding: scripts Lua, templates `.wbr`, arquivos soltos em `data\`
- [ ] Tradução para português

## Créditos

- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) e seus colaboradores, baseado no projeto
  [Xenia](https://xenia.jp)
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp), da hedge-dev, pioneiro da recompilação moderna de Xbox 360
- [Kixenia](https://github.com/davicarlos/kixenia), de davicarlos, cuja pesquisa e código de avatar estão em `src/avatar/`
- [libmspack](https://www.cabextract.org.uk/libmspack/), de Stuart Caie
- *Doritos Crash Course*, da Wanako Games / Behaviour Interactive, publicado pela Microsoft Game Studios

## Licença

O nacho-recomp é distribuído sob a [GNU GPL v3](LICENSE). O código de terceiros mantém a licença dele:

| Pasta | Origem | Licença |
|---|---|---|
| `src/avatar/` | adaptado do Kixenia / Xenia | BSD (`src/avatar/LICENSE.kixenia`) |
| `thirdparty/mspack/` | libmspack | LGPL-2.1 (`COPYING.LIB`) |
| SDK (dependência, não incluído) | ReXGlue SDK | BSD-3-Clause |

### Aviso legal

Este repositório **não contém** arquivos do jogo nem do sistema do Xbox 360: nada de `default.xex`, `data.pak`,
código gerado pelo recompilador, executáveis compilados ou assets de avatar. Você precisa da sua própria cópia do
Doritos Crash Course e, para os avatares, da atualização de sistema do 360 e do seu perfil.

Doritos Crash Course e Doritos pertencem aos seus respectivos donos (Frito-Lay, Microsoft, Wanako Games /
Behaviour Interactive). O nacho-recomp é um projeto de fãs, sem vínculo com nenhum deles.
