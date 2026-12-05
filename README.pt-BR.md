# nacho-recomp

[English](README.md) | **Português**

**Doritos Crash Course** (Xbox 360 / XBLA, 2010) recompilado nativamente para PC.

Feito com o [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk)
v0.13.0: o código PowerPC do `default.xex` vira C++ e roda direto no PC, com kernel/XAM, GPU (D3D12/Vulkan)
e áudio fornecidos pelo runtime do ReXGlue.

Os arquivos do jogo vêm do seu próprio dump e **não** devem ser versionados nem distribuídos.

## Status

| Etapa | Situação |
|---|---|
| Extração do pacote STFS e do `data.pak` | ✅ |
| Codegen (26.011 funções, 632 vtables via RTTI) | ✅ — com 1 correção de jump table no manifest |
| Compilação do projeto (Linux clang 20; Windows clang 22 / VS 2026) | ✅ |
| Boot: logos MGS / Snackstrong / Behaviour | ✅ |
| Menu 3D | ✅ renderiza certo em GPU real (Windows, D3D12). O branco estourado era do Vulkan por software |
| Input (controle PS4 via SDL), login de perfil, gameplay | ✅ |
| Avatares | ✅ o avatar do perfil aparece e anima na gameplay (Windows, D3D12); `src/avatar/`, adaptado do Kixenia |

![Boot](docs/img/boot_sequence.png)

## Estrutura

```
nacho-recomp/
├── CMakeLists.txt, CMakePresets.json
├── dcc_manifest.toml     configuração do codegen (inclui a correção da jump table)
├── dev-shell.ps1         prepara o terminal do Windows (VS 2026 + Clang, sem MSYS no PATH)
├── src/
│   ├── main.cpp          app (gerado pelo rexglue init)
│   ├── dcc_hooks.cpp     hooks do jogo (REX_HOOK / REX_DETOUR)
│   └── avatar/           XamAvatar* e LDI* (adaptado do Kixenia)
├── thirdparty/mspack/    libmspack (decodificador LZX)
├── tools/                extratores (STFS, XEX, pak), grafo de chamadas, prepare_avatar.py
├── re/                   mapa de classes do RTTI, imports, script do Ghidra
└── docs/                 notas de engenharia reversa e imagens

Locais (ignorados pelo git):
├── assets/               arquivos do jogo (default.xex, data.pak, ...)  ← game root
├── avatar/               AvatarAssetPack.toc + manifest.bin
├── dumps/                dump XBLA, NAND, perfil, atualização do 360, pak extraído
├── rexglue-sdk/          SDK (clone da tag v0.13.0)
└── generated/, out/      código gerado e build
```

## Avatares

O jogo desenha o avatar do perfil. O runtime precisa de dois arquivos na pasta `avatar/` (fora do git):

```powershell
python tools\prepare_avatar.py --pacote "<pasta da atualização>\$SystemUpdate\FFFE07DF00000002" --perfil "<perfil E000...>"
```

- `avatar/AvatarAssetPack.toc`: peças e animações de avatar do sistema (da atualização 17559 do 360)
- `avatar/manifest.bin`: o avatar do seu perfil

Sem o `manifest.bin` o jogador 1 ganha um avatar aleatório; os outros jogadores sempre ganham aleatórios.
A pasta é procurada em `DCC_AVATAR_DIR`, em `./avatar` e ao lado da pasta `assets`.

## Compilar no Windows

Pré-requisitos: Visual Studio 2026 com **Desktop development with C++** e, em Optional,
**C++ Clang Compiler for Windows** (precisa de Clang 20+). Use uma *x64 Developer PowerShell*:

```powershell
& 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\Tools\Launch-VsDevShell.ps1' -Arch amd64 -HostArch amd64 -SkipAutomaticLocation
```

1. SDK (uma vez só; a instalação registra o SDK pro CMake achar sozinho):

   ```powershell
   git clone --recursive --branch v0.13.0 https://github.com/rexglue/rexglue-sdk.git
   cd rexglue-sdk
   cmake --preset win-amd64
   cmake --build out/build/win-amd64 --target install
   ```

2. Projeto (nesta pasta). O build roda o `rexglue codegen` sozinho e gera `generated/default`:

   ```powershell
   cmake --preset win-amd64
   cmake --build --preset win-amd64-release
   ```

   O C++ gerado tem ~150 MB; a primeira compilação demora. Pra iterar mais rápido dá pra baixar a
   otimização do código gerado com `-DREXGLUE_RECOMP_OPTIMIZATION=O1` no configure.

3. Rodar:

   ```powershell
   out\build\win-amd64\Release\dcc.exe --title.game_root=assets
   ```

   Opções úteis: `--gpu.driver=vulkan` (o padrão no Windows é d3d12), `--log.level=debug`,
   `--gpu.resolution_scale_x=2 --gpu.resolution_scale_y=2`.

## Próximos passos

- [ ] Seletor de perfil (gamertag, XUID e avatar por jogador; importar perfis do 360)
- [ ] Criador de avatar (catálogo do pacote do sistema, cores, altura/peso)
- [ ] Tela dividida com avatares dos perfis de cada controle
- [ ] Melhorias: resolução, widescreen, FPS
- [ ] Modding: scripts Lua, templates `.wbr`, arquivos soltos em `data\`
- [ ] Tradução para português

## Ferramentas

| Script | O que faz |
|---|---|
| `tools/stfs_extract.py <pacote> <saída>` | Extrai pacotes STFS (CON/LIVE/PIRS) |
| `tools/xex_info.py default.xex` | Headers do XEX: seções, imports, libs do XDK, compressão |
| `tools/xex_unpack.py` + `tools/lzxdec.c` | Descriptografa e descomprime o XEX em `default_image.bin` |
| `tools/pak_extract.py data.pak <saída> [--list]` | Extrai o `data.pak` (LZMA) |
| `tools/callgraph.py generated/default callers <func>` | Quem chama uma função no C++ gerado |
| `re/ghidra_apply_rtti_names.py` | Nomeia funções virtuais no Ghidra a partir do RTTI |

Compilar o `lzxdec` (usa o libmspack de `thirdparty/`):
`gcc -O2 -Ithirdparty/mspack -o lzxdec tools/lzxdec.c thirdparty/mspack/lzxd.c thirdparty/mspack/system.c`

## Licença

O código deste projeto é distribuído sob a [GNU GPL v3](LICENSE). Os componentes de terceiros mantêm as
licenças deles (tabela abaixo).

## Aviso legal

Este repositório **não contém** arquivos do jogo nem de sistema do Xbox 360: nada de `default.xex`, `data.pak`,
código gerado pelo recompilador, executáveis compilados ou assets de avatar. Para usar, você precisa da sua própria
cópia do Doritos Crash Course (XBLA), e, para os avatares, da atualização de sistema do 360 e do seu perfil.

Doritos Crash Course pertence aos seus respectivos donos (Microsoft Game Studios, Wanako Games / Behaviour
Interactive, Frito-Lay). Este é um projeto de fãs, sem vínculo com nenhum deles.

### Código de terceiros

| Pasta | Origem | Licença |
|---|---|---|
| `src/avatar/` | adaptado do [Kixenia](https://github.com/davicarlos/kixenia) / Xenia | BSD (`src/avatar/LICENSE.kixenia`) |
| `thirdparty/mspack/` | [libmspack](https://www.cabextract.org.uk/libmspack/) | LGPL-2.1 (`COPYING.LIB`) |
| SDK (dependência, não incluído) | [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) | BSD-3-Clause |
