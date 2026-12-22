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
- [Problemas e registros](#problemas-e-registros)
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

O nacho-recomp é desenvolvido com a ajuda de IA (o Claude, da Anthropic). Toda mudança é revisada e testada
pelo mantenedor antes de entrar.

## Recursos

- **Build nativo**: 26.011 funções PowerPC traduzidas para C++, sem emulador
- **Launcher**: uma janela no estilo da dashboard de 2008 do Xbox 360 que acha os seus pacotes, prepara os
  arquivos do jogo, compila o port e abre o jogo, sem terminal; o seu avatar fica em pé ao lado dos blocos, em 3D,
  e a tela de avatares gira e aproxima o avatar de qualquer perfil e experimenta os prêmios de avatar do jogo;
  **Sistema → Atualizar** acha uma versão nova no GitHub e instala na mesma pasta
- **Seu avatar do Xbox 360**: lido do seu perfil e montado com o pacote de avatar do próprio console
- **Editor de avatar**: aperte **F6** (ou **Back + Y** no controle) durante o jogo para mudar o seu avatar,
  com prévia em 3D, e o jogo troca na hora
- **Perfis**: uma tela "Quem vai jogar?" ao abrir o jogo; cada perfil tem gamertag, XUID, avatar, saves e
  conquistas próprios, e dá para importar perfis do Xbox 360
- **Imagens do jogador**: cada perfil mostra o avatar ou uma imagem do jogador, escolhida no guia entre as que
  vinham em todo Xbox 360 (tiradas da sua atualização de sistema) e as duas que o jogo dá, que aparecem num aviso
  quando você ganha
- **O guia**: o botão **Guide** do controle (ou **F1**) abre um menu do port no estilo do guia do Xbox 360, com
  lâminas para folhear com LB e RB: continuar, conquistas e prêmios de avatar, placares, a imagem do jogador, o
  editor de avatar, jogadores locais, configurações de vídeo, controles e áudio, e sair. As conquistas aparecem na
  parte de baixo da tela no mesmo estilo, e com o `tools/prepare_sounds.py` o guia toca os sons do próprio console
- **Placares locais**: a lâmina **Placares** do guia classifica o melhor tempo de cada perfil em cada uma das 15
  fases do jogo (EUA, Europa e Japão), lido do progresso que eles salvaram, já que os placares do próprio jogo
  precisam da Xbox LIVE
- **Conquistas**: as 12 conquistas do jogo (15 com o segundo update) desbloqueiam e ficam salvas; o botão
  *Achievements* do jogo abre as conquistas no guia (a lista do SDK fica no F7)
- **Updates e DLC**: qualquer um dos dois title updates do jogo é aplicado antes de recompilar, e a DLC *City Lights* se instala a
  partir de uma pasta; os prêmios de avatar do update (um chapéu da Union Jack e um helicóptero) aparecem num
  aviso quando você ganha e ficam no editor de avatar
- **Progresso salvo entre as corridas**: um tempo melhor é gravado alguns segundos depois da linha de chegada,
  quando acaba a comemoração, ou antes se você sair do resultado, então fechar o jogo não perde mais as corridas
  desde a última volta ao menu principal
- **Controles**: Xbox e PS4 via SDL3, e o teclado como controle do jogador 1 (WASD ou as setas, Espaço pula,
  Shift corre), com cada tecla trocada no guia
- **Multiplayer local**: a tela dividida do jogo para 2 a 4 jogadores, com um controle para cada um ou com o
  teclado como um deles; cada jogador entra com um perfil próprio (gamertag, avatar e saves) na lâmina
  **Jogadores** do guia, ou quando o jogo pede
- Renderização em **Direct3D 12 e Vulkan**, com escala de resolução
- **Kit de engenharia reversa**: extratores de STFS, XEX e `data.pak`, mapa RTTI com 632 classes da engine e
  script para o Ghidra

## Como os avatares funcionam

O jogo usa a biblioteca `XAVATAR` da Microsoft, que pede ao sistema do console o avatar do perfil logado. No PC,
o nacho-recomp responde a esses pedidos. Quando o editor de avatar salva, ele manda pro jogo a notificação de
"avatar mudou" do console (`XN_SYS_AVATARCHANGED`), e o jogo pede o avatar de novo:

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
    editor["Editor de avatar<br/>(F6)"] -- salva --> manifest
    editor -. "XN_SYS_AVATARCHANGED" .-> mgr

    classDef code fill:#1a0d3d,stroke:#29e3ff,color:#ffffff
    classDef data fill:#2c1609,stroke:#ff7a18,color:#ffd0a0
    class mgr,lib,hooks,editor code
    class manifest,pack,pak data
```

## Como usar

### Requisitos do sistema

| | Mínimo (estimado) | Recomendado (testado) |
|---|---|---|
| **Sistema** | Windows 10 64-bit | Windows 11 64-bit |
| **Processador** | Intel Core i5-4460 ou AMD Ryzen 3 1200 | Intel Core i5-12400 ou AMD Ryzen 5 5600 (testado num i5-13450HX e num i5-14450HX) |
| **Memória** | 8 GB | 16 GB |
| **Placa de vídeo** | NVIDIA GeForce GTX 750 Ti ou AMD Radeon RX 460 | NVIDIA GeForce RTX 3050 (testada) ou AMD Radeon RX 5500 XT |
| **Armazenamento** | 2 GB para o jogo e a compilação, e uns 10 GB para o Visual Studio | O mesmo, num SSD |
| **Primeira compilação** | Uns 10 minutos | Uns 2 minutos e meio |

O que as peças precisam suportar:

- **Processador:** x86 de 64 bits com SSE4.1, para o qual todo programa do ReXGlue é compilado. A Intel tem desde
  o Core 2 de 2008 (Penryn) e a AMD desde o FX de 2011 (Bulldozer); o Phenom II não tem. Não precisa de AVX. A
  compilação compila um arquivo por thread ao mesmo tempo, então menos threads deixam a primeira compilação mais
  longa.
- **Placa de vídeo:** DirectX 12 com feature level 11_0, que o renderizador pede. A NVIDIA tem desde a GeForce 600
  (Kepler), a AMD desde a Radeon HD 7000 (GCN) e a Intel desde a HD Graphics do Core de 4ª geração (Haswell),
  mas os vídeos integrados dessa época são lentos demais para jogar (abaixo).
- **Memória:** cada compilador trabalhando usa uns 0,3 GB, e a compilação roda tantos quantos threads o
  processador tiver, mais dois. Quando a memória acaba, o launcher compila de novo com menos de cada vez.

Testados até agora:

| PC | Primeira compilação | Jogo |
|---|---|---|
| Intel Core i5-14450HX, 16 GB, NVIDIA GeForce RTX 5050 | 1 min 13 s | |
| Intel Core i5-13450HX, 16 GB, NVIDIA GeForce RTX 3050 6 GB | 2 min 20 s | 60 fps |
| Intel Core i5-6300HQ (4 threads), Intel HD Graphics 530 | 9 min | 9 a 11 fps: lento demais para jogar |

O mínimo é uma estimativa a partir do que a compilação e o renderizador precisam, e desses PCs. Em vídeo
integrado, experimente **Modo de renderização → Rápido** na lâmina Vídeo do guia. Se você jogar em outra coisa,
conte como foi numa [issue](https://github.com/Otakinho-Radiscal/Nacho-recomp/issues).

### O que você precisa

- Windows 10/11 x64 com o **Visual Studio 2026**: *Desenvolvimento para desktop com C++* e *Compilador C++ Clang
  para Windows* (Clang 20 ou mais novo). O código do jogo vira C++ e é compilado no seu PC: um jogo compilado não
  pode ser distribuído, então cada um compila o seu. Sem ele, o **Compilar → Compilador** do launcher abre o
  instalador da Microsoft com isso já marcado (o Build Tools, sem a IDE): você aceita a licença da Microsoft lá e
  clica em Instalar. Nada da Microsoft vem junto com o nacho-recomp.
- Os seus próprios arquivos, do seu Xbox 360:

| O quê | Onde fica no console | Pra que serve |
|---|---|---|
| **Doritos Crash Course** (title ID `58410A71`), obrigatório | `Content\0000000000000000\58410A71\000D0000\` | O jogo |
| Um dos dois title updates dele, o segundo se você tiver | `Content\0000000000000000\58410A71\000B0000\` | O save em arquivo, os prêmios de avatar e a DLC City Lights; o segundo também as três conquistas da DLC |
| A DLC *City Lights* | `Content\0000000000000000\58410A71\00000002\` | Londres e Vegas (precisa de um title update) |
| A **atualização de sistema 17559** (a versão USB, `$SystemUpdate`) | A atualização offline da Microsoft | As peças de avatar, os sons do guia, as imagens do jogador do console |
| O seu **perfil** (`E000...`) | `Content\E000...\FFFE07D1\00010000\` | O seu avatar, a imagem do jogador, o XUID e as conquistas |

Sem a atualização de sistema, os jogadores ganham avatares aleatórios, o guia fica mudo e a única imagem do jogador
é a do avatar; sem perfil, você cria um no jogo.

Os arquivos pelo nome, como ficam no console. O launcher reconhece um pacote pelo que tem dentro, então uma cópia
renomeada também serve.

| O quê | Arquivo |
|---|---|
| O jogo | `58410A71\000D0000\AC156E0F6A8E78FA306375D57C1210050E46DE4E58` |
| O segundo title update (versão 0.0.2.2) | `58410A71\000B0000\tu00000001_00000000` |
| O primeiro title update (versão 0.0.1.2) | `58410A71\000B0000\tu00000002_00000000` |
| A DLC City Lights | `58410A71\00000002\5C5E4648EC4191422AD927380710447E3968017158` |
| A atualização de sistema: sons e imagens do jogador | `$SystemUpdate\su20076000_00000000` |
| A atualização de sistema: peças de avatar | `$SystemUpdate\FFFE07DF00000002` |
| O seu perfil | `FFFE07D1\00010000\E000...`, com o nome do XUID do seu perfil |

Os nomes dos title updates vão ao contrário da ordem deles: o `tu00000002` é o primeiro. Com os dois, o launcher
aplica o segundo, seja qual for o nome; ele lê a versão a que cada um leva o jogo.

**Região:** o port foi feito a partir da versão World, e o XEX dela está marcado para todas as regiões
(`0xFFFFFFFF`). Uma cópia de um console de qualquer região deve funcionar, e nada no port confere a região.

O nacho-recomp nunca precisa de dump da NAND, keyvault, chaves do console ou conta da Microsoft, e ninguém deve
pedir isso a você. Guarde isso só pra você.

### Com o launcher

1. Em [Releases](https://github.com/Otakinho-Radiscal/Nacho-recomp/releases), baixe o
   `nacho-recomp-<versão>-setup.exe` e instale, ou baixe o zip e extraia. Nos dois casos, use uma pasta sua num
   disco com uns 2 GB livres, fora de *Arquivos de Programas*: os arquivos do jogo, os perfis, os saves e a
   compilação ficam nela.
2. Abra o **nacho-recomp**. Em **Arquivos do jogo**, **Procurar numa pasta**: escolha o HD do console, um
   pendrive ou uma pasta com as suas cópias (ou arraste para a janela). Ele lista o que achou; se achou um perfil,
   digite a gamertag dele (o pacote não tem), e aperte **Preparar**: ele extrai o jogo, aplica o title update,
   copia a DLC, tira as peças de avatar, os sons e as imagens, e importa o perfil.
3. **Compilar agora**. A primeira compilação transforma o jogo inteiro em C++ e compila: de cerca de 1 minuto e 15
   (num i5-14450HX com 16 GB de RAM) a 2 e meio (num i5-13450HX), mais em PCs mais lentos. O launcher mostra quanto
   falta. As próximas são rápidas.
4. **Jogar**.

O release traz o ReXGlue SDK já compilado e um Python próprio. Dois pacotes vêm do PyPI na primeira vez que são
usados: o cryptography, que decripta o title update em segundos em vez de minutos (uns 4 MB), e o PyAV, para os
sons do guia (uns 40 MB).

**Atualizações.** Ao abrir, o launcher pergunta ao GitHub qual é o release mais novo. **Sistema → Atualizar**
mostra: o A baixa o instalador (com o SHA-256 conferido com o do GitHub) e fecha o launcher, e o instalador põe a
versão nova na mesma pasta, mantendo os arquivos do jogo, os perfis, os saves e as configurações. O Windows pode
avisar sobre o instalador, que não é assinado. A primeira compilação depois de uma atualização é do zero. Uma pasta
que é uma cópia do repositório se atualiza com `git pull`.

Tudo o que os comandos do launcher escrevem também vai para `logs/` na pasta (`prepare.log`, `build.log`), então
dá para ler inteiro um passo que deu errado. Quando o compilador trava no meio da compilação, o que quase sempre é
o computador ficando sem memória com vários arquivos grandes do jogo compilando ao mesmo tempo, o launcher tenta
de novo sozinho com menos arquivos de cada vez.

### Na mão

O launcher faz estes passos. Para fazer você mesmo, você também precisa do CMake 3.25+, do Ninja, do Git e do
Python 3.

#### 1. Prepare o terminal

```powershell
. .\dev-shell.ps1
```

Ele carrega o shell de desenvolvedor do Visual Studio, coloca o Clang no PATH e tira dele o MSYS2/devkitPro/Cygwin.

#### 2. Compile o ReXGlue SDK (uma vez)

```powershell
.\tools\build_sdk.ps1
```

Ele baixa o ReXGlue v0.13.0 em `rexglue-sdk\` (só essa versão, sem o histórico), aplica os patches de
`patches\rexglue-sdk\` e compila só o que o port usa: a configuração Release, sem os testes do SDK, sem o profiler
Tracy e sem os arquivos de depuração `.pdb`. Para depurar ou medir o port, `.\tools\build_sdk.ps1 -Full` compila
também Debug e RelWithDebInfo, com o Tracy e os `.pdb`; demora umas três vezes mais e ocupa umas dez vezes mais.
`-Prune` apaga a pasta de build do SDK depois de instalar (o port usa a `rexglue-sdk\out\install`), e aí o próximo
build do SDK começa do zero.

O primeiro patch faz o jogo ver a gamertag e o XUID do perfil escolhido (o ReXGlue tem um perfil "User" fixo).
O segundo conserta o save com o update: o ReXGlue lia o nome do save depois que o jogo já tinha reaproveitado a
memória onde ele estava. O terceiro deixa o teclado como controle aceitar Shift, Ctrl e Alt sozinhos como teclas,
e impede que um deles segurado trave as outras teclas (correr no Shift enquanto pula no Espaço). Depois de puxar um
patch novo, rode o `.\tools\build_sdk.ps1` de novo: ele aplica só os novos. O quarto faz do teclado um jogador
próprio (`hid.mnk_user`). O quinto responde um ajuste de perfil que nunca foi gravado como um console responde,
com o tipo dele e sem dados: sem ele o jogo lia o save com a cópia do ajuste errado, passando do fim do buffer, o
que estragava os dados do jogador 2. O sexto entra com os jogadores 2 a 4 com perfis próprios.

#### 3. Extraia o jogo

```powershell
python tools\stfs_extract.py "<caminho do seu pacote 58410A71>" assets
```

Depois extraia os nomes e ícones das conquistas para a tela de conquistas:

```powershell
rexglue-sdk\out\install\win-amd64\bin\rexglue.exe init achievements assets\default.xex assets\metadata
```

#### 4. Compile

```powershell
cmake --preset win-amd64
cmake --build --preset win-amd64-release
```

O build roda o `rexglue codegen` e depois compila todo o C++ gerado, então a primeira vez demora (cerca de 1 minuto
e 15 num i5-14450HX com 16 GB de RAM, 2 e meio num i5-13450HX). Para iterar mais rápido, configure com
`-DREXGLUE_RECOMP_OPTIMIZATION=O1`.

#### 5. Configure avatares e perfis (opcional)

```powershell
python tools\prepare_avatar.py --pacote "<atualização>\$SystemUpdate\FFFE07DF00000002" --perfil "<perfil E000...>"
```

Isso gera o `avatar/AvatarAssetPack.toc`, as peças de que todo avatar é feito, e o `avatar/manifest.bin`, o avatar
do seu perfil. Sem eles, os jogadores ganham avatares aleatórios.

Ao abrir, o jogo pergunta quem vai jogar. Escolha um perfil ou crie um (o avatar vem aleatório, menos no primeiro,
que fica com o `avatar/manifest.bin`). Os perfis ficam em `profiles/<gamertag>/`. O primeiro perfil a jogar também fica com o
progresso, as conquistas e os saves de antes de existirem perfis. Para trazer um perfil do Xbox 360
com XUID, avatar e as conquistas do Doritos Crash Course:

```powershell
python tools\import_profile.py "<perfil E000...>" --gamertag "<sua gamertag>"
```

A gamertag não dá para ler do pacote (fica no arquivo Account do perfil, que é criptografado), então passe com
`--gamertag`. A importação traz também a imagem do jogador do perfil; `--picture-only` dá a imagem a um perfil
importado antes. Para pular a tela "Quem vai jogar?", defina a variável de ambiente `DCC_PROFILE` com uma gamertag.

Para mudar o avatar, aperte **F6** (ou **Back + Y**) durante o jogo. O editor segue o do Xbox 360 (*Minhas
características*, *Meu estilo*, *Escolha um avatar novo*) e funciona com o controle, o teclado (setas, Enter, Esc,
Ctrl+Z, Q/E para girar) ou o mouse. *Salvar e sair* grava o `manifest.bin` do perfil; o primeiro salvamento guarda o
arquivo antigo como `manifest.orig.bin`. Os visuais salvos ficam na pasta `outfits/` do perfil. Os controles do jogo
ficam pausados enquanto o editor está aberto.

O guia (botão **Guide** do controle, ou **F1**) toca os sons do próprio console quando eles estão em `sounds/`.
Eles vêm da mesma atualização de sistema:

```powershell
python tools\prepare_sounds.py --pacote "<atualização>\$SystemUpdate\su20076000_00000000"
```

Os sons são XMA, então o script precisa do PyAV (`pip install av`) ou do `ffmpeg` no PATH. Sem eles o guia fica
mudo. No Windows, a Xbox Game Bar pega o botão Guide por padrão: desligue *Abrir a Xbox Game Bar usando este botão
em um controle* em Configurações → Jogos → Xbox Game Bar, ou use o F1. No guia, LB e RB (ou Page Up e Page Down)
trocam de lâmina, A seleciona, B volta e Y sai do jogo (depois de perguntar).

A lâmina **Vídeo** do guia tem a tela cheia e o modo dela (sem bordas ou exclusiva), a resolução da janela ou da
tela cheia exclusiva, a resolução de renderização (até 4 vezes a do console), o anti-aliasing (FXAA), o filtro de
texturas, a sincronia vertical, o modo de renderização (rápido ou preciso) e a API gráfica (Direct3D 12 ou Vulkan);
embaixo de cada opção, uma linha diz o que ela faz. **Configurações** tem o volume, a vibração e os sons do guia.
Elas ficam no `dcc.toml`, na pasta do port; se o jogo parar de abrir depois de uma mudança, o **Sistema →
Restaurar ajustes** do launcher volta tudo para o padrão (as antigas ficam no `dcc.previous.toml`).

**Teclado.** O teclado joga como o controle do jogador 1, junto com qualquer controle: WASD ou as setas andam
(para baixo agacha), Espaço pula, Shift corre, Esc pausa, Enter confirma e Backspace volta. A lâmina
**Controles** do guia mostra as teclas de cada botão do controle e troca uma por uma: A num botão, e depois a
tecla nova, que sai de qualquer outro botão que a tinha (um botão do mouse também serve, embora o jogo em si não
use o mouse). **Restaurar teclas** volta as teclas do port, e *Teclado como controle* desliga. *Teclado joga
como* faz dele um jogador próprio (2 a 4), para o multiplayer local com menos controles.

**Multiplayer local.** Ligue um controle para cada jogador (ou ponha *Teclado joga como* em Jogador 2 e jogue no
teclado) e escolha *Local Multiplayer* no jogo. Cada jogador que entra faz login, como num console: quando o jogo
pede, o guia abre na lâmina **Jogadores** para o controle que apertou A ou Start, com os perfis de `profiles/` que
ninguém está usando e *Novo jogador*, que cria um perfil "Jogador 2" (3 ou 4) na primeira vez. Qualquer controle ou
o teclado escolhe ali. No guia, RB na primeira lâmina (a da sua gamertag) também leva até ela, para entrar com um
jogador antes do jogo pedir, trocar quem joga como ele ou tirá-lo. Cada jogador guarda o próprio avatar, melhores
tempos e saves na pasta do perfil; as conquistas são do jogador 1.

*Imagem do jogador*, no guia, escolhe o que o perfil mostra em cima do guia e na tela "Quem vai jogar?": o avatar,
uma das 13 imagens que vinham em todo Xbox 360, ou uma das duas que o jogo dá (bloqueadas até você ganhar). As
imagens do console vêm da mesma atualização de sistema:

```powershell
python tools\prepare_gamerpics.py --pacote "<atualização>\$SystemUpdate\su20076000_00000000"
```

Elas vão para `gamerpics/`. A escolha fica na pasta do perfil (`gamerpic.txt` e `gamerpic.png`), e as imagens que
o jogo deu ficam em `gamerpics.txt`.

#### 6. Update e a DLC City Lights (opcional)

A DLC *City Lights* (pistas de Londres e Vegas) precisa de um title update. O jogo teve dois: o primeiro (versão
0.0.1.2, o pacote `tu00000002_00000000`) e o segundo (0.0.2.2, `tu00000001_00000000`), que também traz as três
conquistas da DLC. Use o segundo se tiver. O console aplica o update toda vez que o jogo carrega; um jogo
recompilado precisa dele antes do codegen, então ele é aplicado no `default.xex` uma vez só. Pegue o pacote do
update no HD do console (`Content\0000000000000000\58410A71\000B0000\`) e rode:

```powershell
python tools\apply_title_update.py "<caminho do tu00000001_00000000>"
rexglue-sdk\out\install\win-amd64\bin\rexglue.exe init achievements assets\default.xex assets\metadata
cmake --build --preset win-amd64-release
```

O primeiro comando aplica o update no `assets\default.xex` (o original fica como `assets\default.base.xex`) e
põe os outros arquivos do update em `update\`, que o jogo monta como `update:`. O segundo pega as conquistas
novas. O build percebe a versão nova sozinho: passa a usar o `dcc_tu_manifest.toml` (o `dcc_tu1_manifest.toml` com o
primeiro update) e gera o código em `generated\tu\` (`generated\tu1\`), então esse build demora como o primeiro.
Aplicar o outro update depois parte de novo do original, guardado em `assets\default.base.xex`. `python tools\apply_title_update.py --revert` volta o
jogo original (rode o comando das conquistas de novo depois).

Para a DLC, copie o pacote dela (`Content\0000000000000000\58410A71\00000002\<nome comprido>`) para uma pasta
`dlc\` ao lado de `assets\`. Na primeira vez que o jogo abre com ela, ela é instalada em
`user\0000000000000000\58410A71\00000002\` ao lado do `dcc.exe`; depois disso a cópia em `dlc\` não é mais
necessária. O pacote não registra a compra (o console guarda isso nas licenças dele), então o nacho-recomp diz pro
jogo que a DLC foi comprada: use a City Lights que é sua.

Com o update, o jogo guarda o progresso num arquivo de save: na primeira vez ele diz que não achou save e pede um
dispositivo de armazenamento. Aperte A.

O update também dá dois itens de avatar como prêmio, um chapéu da Union Jack e um helicóptero, que vêm em
`update\AvatarAwards`. Quando o jogo dá um deles, ele fica guardado no perfil (`avatar_awards.txt` na pasta dele)
e aparece primeiro em *Headwear* ou *Props* no editor de avatar.

#### 7. Jogue

```powershell
out\build\win-amd64\Release\dcc.exe --title.game_root=assets
```

Opções úteis: `--gpu.driver=vulkan`, `--gpu.resolution_scale_x=2 --gpu.resolution_scale_y=2`,
`--log.level=debug`.

Rode da pasta do port, como acima: o jogo acha o `assets\`, o `profiles\` e o `avatar\` a partir dela. As
conquistas desbloqueadas de cada perfil ficam salvas em `user\achievements\<XUID>\58410A71.toml`, na pasta do port.

## Problemas e registros

### Registros

| O quê | Onde | O que tem |
|---|---|---|
| O launcher | **Sistema → Registro** | Tudo o que os comandos dele disseram desde que abriu |
| Preparar, Compilar e os prêmios de avatar | `logs\prepare.log`, `logs\build.log`, `logs\awards.log` | A última execução, inteira; a anterior fica em `*.previous.log` |
| O jogo | `logs\dcc_001.log`, `dcc_002.log`, ... | Um para cada vez que o jogo abre; o número mais alto é o mais recente. Os mais antigos saem depois de 20 MB |
| O rexglue do SDK (conquistas, geração de código) | `rexglue-sdk\out\install\win-amd64\bin\logs\rexglue_001.log`, ... | Um para cada vez que ele roda |
| Um relatório | `logs\nacho-recomp-report.txt` | A versão, o PC e os registros que importam, feito pelo **Avisar do problema** (abaixo) |

Quando algo dá errado, a mensagem do launcher termina dizendo qual registro tem tudo.

Quando uma compilação falha, o launcher limpa o que as compilações anteriores deixaram (o cache do CMake, os
arquivos compilados, o código gerado) e compila mais uma vez do zero sozinho, então uma compilação interrompida
não precisa de uma instalação limpa. O **Compilar → Compilar do zero** faz o mesmo a qualquer hora. A limpeza nunca
mexe no que o jogo guarda: os saves, os dados de jogo dos perfis, a DLC que ele instalou e o cache de shaders em
`user\`, e as configurações dele no `dcc.toml`, os dois na pasta do port. Até a 0.1.4 eles ficavam ao lado do jogo,
em `out\build\win-amd64\Release\`; o jogo muda eles de lugar na primeira vez que abre.

### Erros comuns

| Mensagem | O que fazer |
|---|---|
| Não achei o Visual Studio com o componente Clang. | Em **Compilar**, escolha **Compilador**: o instalador da Microsoft abre com o C++ e o Clang marcados. Ou instale o Visual Studio 2026 com *Desenvolvimento para desktop com C++*, e o *Compilador C++ Clang para Windows* em *Componentes individuais*. |
| Falta: ... | O canal **Compilar** mostra o que falta: o compilador, ou o CMake e o Ninja, que vêm com o Visual Studio. |
| Nada que o port usa está em ... | Essa pasta não tem nenhum dos arquivos acima: escolha a pasta `Content` do HD do console, ou a pasta com as suas cópias. |
| O jogo ainda não está em assets/: procure ele em Arquivos do jogo antes. | **Arquivos do jogo → Procurar numa pasta** e depois **Preparar**, antes de compilar. |
| "..." não serve de gamertag aqui | Até 15 letras, números e espaços, começando com uma letra. |
| Esse AvatarAssetPack.toc é de uma versão que o port não lê. | Use as peças de avatar da atualização de sistema 17559 (`FFFE07DF00000002`). |
| O PyPI não respondeu: tem internet? | O cryptography e o PyAV vêm da internet na primeira vez que são usados. Sem eles o title update é aplicado do mesmo jeito, só que mais devagar, e os sons do guia ficam de fora: rode o **Preparar** de novo quando tiver internet. |
| O dcc.exe está aberto: feche o jogo e tente de novo. | Feche o jogo e compile de novo. |
| O jogo fecha ao abrir, depois de uma mudança no Vídeo do guia | **Sistema → Restaurar ajustes**, no launcher. |
| rexglue.exe parou com um erro (0xC0000005, um acesso inválido à memória). | Mande um relatório (**Avisar do problema**): ele tem o registro do rexglue e qual runtime do Visual C++ cada programa usou. Desde a 0.1.5 o release traz o próprio runtime junto do rexglue.exe e o launcher põe um junto do dcc.exe. |
| O compilador travou mesmo compilando um arquivo de cada vez. | Feche outros programas, veja se o disco tem espaço livre e compile de novo. Se continuar, abra uma issue com o `logs\build.log`. |
| O assets/default.xex é a versão ..., que o port não conhece | **Prepare** de novo com um title update que o port conhece (0.0.1.2 ou 0.0.2.2): ele parte do jogo original. |
| cmake.exe parou com um erro (1). | O launcher já limpou e tentou de novo do zero. As linhas logo acima no registro dizem o motivo, e o `logs\build.log` tem tudo. |
| O Windows protegeu o computador | O instalador ainda não é assinado: **Mais informações → Executar assim mesmo**. |

### Avisando de um problema

Quando um passo dá errado, ou o jogo fecha com um erro, a mensagem do launcher tem o **Y Avisar do problema**, e o
**Sistema → Avisar de um problema** faz o mesmo a qualquer hora. Ele salva o `logs\nacho-recomp-report.txt` com a
versão, o seu Windows, processador, placa de vídeo e memória, o que a pasta tem e os registros que importam (o
daquele passo, ou o último do jogo), com as suas gamertags, XUIDs e o nome do usuário do Windows escondidos. Depois
ele abre a pasta e uma issue nova no GitHub, já preenchida: escreva o que você estava fazendo, anexe o arquivo e
envie.

Sem o launcher, abra uma [issue](https://github.com/Otakinho-Radiscal/Nacho-recomp/issues) com o que você fez e o
que aconteceu, a versão, o seu processador, placa de vídeo e memória, e o registro daquele passo. Os registros podem
ter a sua gamertag e o XUID do seu perfil (`E000...`): troque eles se preferir não mostrar.

Nunca anexe os arquivos do jogo, o seu perfil, um dump da NAND ou uma keyvault.

## Estrutura

```
nacho-recomp/
├── launcher/               o launcher: a janela (src/, SDL3 e Dear ImGui), o script que faz o trabalho
│                           (py/nacho_setup.py, que roda as ferramentas) e o instalador (installer/, Inno Setup)
├── src/
│   ├── main.cpp            ponto de entrada do app
│   ├── autosave.cpp        salva o progresso depois que uma corrida melhora um tempo
│   ├── dcc_hooks.cpp       hooks do jogo (REX_HOOK / REX_DETOUR)
│   ├── avatar/             exports XamAvatar* e LDI* (adaptado do Kixenia)
│   │   └── ui/             editor de avatar (overlay) e renderizador de avatar na CPU
│   ├── guide/              o guia (botão Guide / F1), os avisos e os sons
│   ├── profile/            perfis, imagens do jogador e a tela "Quem vai jogar?"
│   ├── ui/                 fontes, texturas, desenho e o controle, usados pelas telas
│   └── xam/                telas do sistema que o jogo abre (conquistas)
├── patches/rexglue-sdk/    patches do SDK (perfis, saves, teclado, jogadores locais)
├── thirdparty/mspack/      libmspack (decodificador LZX)
├── thirdparty/stb/         stb_image (decodificador PNG, para as figuras das conquistas e prêmios)
├── tools/                  extratores de STFS / XEX / pak, grafo de chamadas, prepare_avatar.py, prepare_sounds.py, prepare_gamerpics.py, build_sdk.ps1
├── re/                     mapa de classes do RTTI, lista de imports, script do Ghidra
├── docs/                   notas de engenharia reversa
├── dcc_manifest.toml       configuração do codegen do jogo original (uma jump table manual)
├── dcc_tu_manifest.toml    configuração do codegen do segundo title update (0.0.2.2)
├── dcc_tu1_manifest.toml   configuração do codegen do primeiro title update (0.0.1.2)
├── dev-shell.ps1           terminal de build do Windows
└── .github/workflows/      sdk.yml: monta o SDK com os patches no GitHub e empacota num zip; release.yml:
                            empacota o launcher, o código, o SDK compilado e o Python num zip e num instalador
```

`assets/`, `update/`, `dlc/`, `avatar/`, `sounds/`, `gamerpics/`, `profiles/`, `dumps/`, `rexglue-sdk/`, `generated/`, `out/`,
`launcher/python/`, `logs/`, `user/` e `dcc.toml` ficam só na sua máquina e são ignorados pelo git.

## Ferramentas

| Script | O que faz |
|---|---|
| `tools/stfs_extract.py <pacote> <saída>` | Extrai pacotes STFS (CON / LIVE / PIRS) |
| `tools/xex_info.py default.xex` | Mostra os headers do XEX: seções, imports, bibliotecas do XDK, compressão |
| `tools/xex_unpack.py` + `tools/lzxdec.c` | Descriptografa e descomprime o XEX numa imagem de memória |
| `tools/pak_extract.py data.pak <saída> [--list]` | Extrai o `data.pak` do jogo (LZMA) |
| `tools/callgraph.py generated/default callers <func>` | Mostra quem chama uma função no C++ gerado (`generated/tu` com o update) |
| `tools/prepare_avatar.py` | Monta a pasta `avatar/` a partir da atualização do sistema e de um perfil |
| `tools/prepare_sounds.py` | Tira os sons do guia da atualização do sistema para `sounds/` |
| `tools/prepare_gamerpics.py` | Tira as imagens do jogador do console da atualização do sistema para `gamerpics/` |
| `tools/import_profile.py` | Transforma um perfil do Xbox 360 num perfil daqui (XUID, avatar, conquistas) |
| `tools/prepare_avatar_awards.py` | Tira os prêmios de avatar do jogo do title update para `avatar/awards/`, para o launcher |
| `launcher/py/nacho_setup.py <comando>` | O que o launcher roda: `status`, `toolchain`, `inspect`, `prepare`, `build`, `awards` |
| `tools/apply_title_update.py <pacote do TU>` | Aplica o title update no `default.xex` para recompilar (`--revert` desfaz) |
| `tools/build_sdk.ps1 [-Full] [-Prune]` | Baixa, aplica os patches e compila o ReXGlue SDK (enxuto por padrão) |
| `re/ghidra_apply_rtti_names.py` | Nomeia as funções virtuais no Ghidra a partir do mapa RTTI |

## Roadmap

- [x] Recompilar, compilar e chegar nos menus
- [x] Gameplay com suporte a controle
- [x] Avatares do Xbox 360 a partir do perfil do jogador
- [x] Seletor de perfil (gamertag, XUID, avatar, saves e conquistas por perfil; importar perfis do 360)
- [x] Editor de avatar (características, estilo, cores, tamanho do corpo, avatares novos, visuais)
- [x] Os dois title updates e a DLC City Lights
- [x] Menu do port no botão Guide do controle, no estilo do guia do Xbox 360, com a tela e os avisos de
  conquista no mesmo estilo
- [x] Avisos de prêmio de avatar no estilo do guia
- [x] Imagens do jogador: as do console e as do jogo, escolhidas no guia e mostradas em "Quem vai jogar?"
- [x] Um launcher que prepara os arquivos do jogo, compila o port e abre o jogo, no estilo da dashboard de 2008,
  com os avatares em 3D; distribuído como instalador e zip, com um SDK enxuto
- [x] Teclado como controle, com cada tecla trocada no guia
- [x] Placar local com os melhores tempos (as fases da DLC e o Hard Japan ainda faltam)
- [x] Botão de atualizar no launcher
- [x] Multiplayer local: os jogadores 2 a 4 entram com perfis próprios, pelo guia
- [ ] Tela dividida com o avatar de cada controle
- [ ] Modo online (um port de PC não entra na Xbox LIVE, então por um servidor da comunidade)
- [x] Opções gráficas no guia: resolução, resolução de renderização até 4x, anti-aliasing, filtro de texturas,
  modo de renderização e API gráfica (o jogo já roda a 60 fps)
- [ ] Modding: scripts Lua, templates `.wbr`, arquivos soltos em `data\`
- [ ] Tradução para português

## Créditos

- [ReXGlue SDK](https://github.com/rexglue/rexglue-sdk) e seus colaboradores, baseado no projeto
  [Xenia](https://xenia.jp)
- [XenonRecomp](https://github.com/hedge-dev/XenonRecomp), da hedge-dev, pioneiro da recompilação moderna de Xbox 360
- [Kixenia](https://github.com/davicarlos/kixenia), de davicarlos, cuja pesquisa, editor e renderizador de avatar estão em `src/avatar/`
- [libmspack](https://www.cabextract.org.uk/libmspack/), de Stuart Caie
- *Doritos Crash Course*, da Wanako Games / Behaviour Interactive, publicado pela Microsoft Game Studios

## Licença

O nacho-recomp é distribuído sob a [GNU GPL v3](LICENSE). O código de terceiros mantém a licença dele:

| Pasta | Origem | Licença |
|---|---|---|
| `src/avatar/` | adaptado do Kixenia / Xenia | BSD (`src/avatar/LICENSE.kixenia`) |
| `thirdparty/mspack/` | libmspack | LGPL-2.1 (`COPYING.LIB`) |
| `thirdparty/stb/` | stb_image | MIT ou domínio público (no próprio arquivo) |
| ReXGlue SDK (fora do repositório; compilado, nos releases) | ReXGlue | BSD-3-Clause |
| As bibliotecas do launcher (nos releases) | SDL3 / Dear ImGui | zlib / MIT |
| O Python do launcher (nos releases) | Python | PSF |

### Aviso legal

Este repositório **não contém** arquivos do jogo nem do sistema do Xbox 360: nada de `default.xex`, `data.pak`,
código gerado pelo recompilador, executáveis compilados, assets de avatar, sons do console ou imagens do jogador, e
os releases também não: eles trazem o launcher, o código do port, o ReXGlue SDK e o Python. Você precisa da sua
própria cópia do Doritos Crash Course e, para os avatares e os sons e imagens do guia, da atualização de sistema do 360 e do
seu perfil.

Doritos Crash Course e Doritos pertencem aos seus respectivos donos (Frito-Lay, Microsoft, Wanako Games /
Behaviour Interactive). O nacho-recomp é um projeto de fãs, sem vínculo com nenhum deles.
