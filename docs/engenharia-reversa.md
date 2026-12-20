# Notas de engenharia reversa — Doritos Crash Course (XBLA)

## Pacote e executável

| Item | Valor |
|---|---|
| Pacote | STFS `LIVE`, content type `000D0000` (Arcade), read-only ("female"), 14.909 blocos |
| Title ID / Media ID | `58410A71` / `261A2859`, versão 2, build de 2010-12-01 |
| Arquivos | `default.xex` (4,5 MB), `data.pak` (55,7 MB), ícones e `ArcadeInfo.xml` |
| XEX | XEX2, AES (chave retail) + LZX (janela 0x8000), páginas de 64 KB |
| Base / entry point | `0x82000000` / `0x823E1790` |
| Seções | `0x82000000–0x821A0000` rdata, `0x821A0000–0x82A00000` código, `0x82A00000–0x83210000` dados |
| XDK | 2.0.11626 (VS 2010 / compilador 16.0.10224) |
| Libs estáticas | XAPILIB, D3D9, D3DX9, XGRAPHC, XAUDIO2, XMCORE, XMP, **XAVATAR**, **XCAM**, XMIC, XHV2, XONLINE, XPARTY, QNETXA2, XRNSS/XRNMS, LIBCPMT |
| Imports | 166 do `xboxkrnl.exe` + 92 do `xam.xex` (lista em `imports_status.tsv`) |

`tools/xex_info.py` mostra os headers; `tools/xex_unpack.py` + `tools/lzxdec.c` geram
`default_image.bin` (imagem em memória, base `0x82000000`) pra abrir no Ghidra/IDA.

## Recompilação (ReXGlue 0.13.0)

- 26.011 funções registradas; 632 vtables achadas pelo RTTI do MSVC (`vtables.tsv`), 25.270 slots
  mapeados pra 5.116 funções distintas (`vtable_slots.tsv`).
- Millicode: `__savegprlr_14 = 0x825D5A80`, `__restgprlr_14 = 0x825D5AD0`, `__savefpr_14 = 0x825D6000`,
  `__restfpr_14 = 0x825D604C`, `__savevmx_14 = 0x825D7040`, `__savevmx_64 = 0x825D70D4`,
  `__restvmx_14 = 0x825D72D8`, `__restvmx_64 = 0x825D736C`.
- **Única correção necessária até agora**: o `switch` de `sub_8285DCB0` (bctr em `0x8285DCF4`) usa uma
  tabela de bytes em `0x820ECEF8` sem checagem de limite. A tabela real tem 16 entradas
  (`0c 0c 0c 0c 42 0c 0c 0c 0c 00 0c 0c 00 00 00 00`); logo depois vem a tabela de outra função
  (`1f 25 2b 31 39 3f …`, passo uniforme de 0x18). A detecção automática lia as duas juntas, puxava o
  corpo de `sub_8285DE00` pra dentro e o C++ gerado não compilava (labels inexistentes). O índice 4 (`0x42`)
  é um tail-call legítimo pra `sub_8285DE00`. Corrigido com `[[entrypoint.switch_tables]]` no manifest.
- O log de codegen em nível `debug` mostra `cannot seal (N unresolved)` quando isso acontece — é o
  primeiro lugar pra olhar se aparecer outro erro de label.

## Imports que o runtime NÃO implementa de verdade (stubs)

| Grupo | Funções | Impacto |
|---|---|---|
| Avatar (XAM) | `XamAvatarGetManifestLocalUser`, `GetAssets`, `GetAssetsResultSize`, `LoadAnimation`, `GetMetadataRandom`, `GetMetadataSignedOutProfile(Count)`; `XamAvatarInitialize` retorna `~0` (falha) | **Crítico** — o jogo é todo baseado no Avatar do jogador |
| LZX do kernel | `LDICreateDecompression`, `LDIDecompress`, `LDIResetDecompression`, `LDIDestroyDecompression` | Só usado pela lib XAVATAR (descompactar assets de avatar) |
| Câmera / mic | `XUsbcam*`, `MicDeviceRequest`, `RmcDeviceRequest` | Irrelevante (Xbox Live Vision) |
| Rede / Live | `XNetConnect`, `XNetQosLookup`, `XNetRegisterKey`… | Multiplayer online; split-screen local não depende disso |
| UI do sistema | `XamShowFriendsUI`, `XamShowAchievementsUI`, `XamShowGamerCardUIForXUID` | Cosmético |

## Avatares (o grande desafio)

Cadeia de chamadas mapeada pelo grafo (`tools/callgraph.py`):

```
AVATARMODELMANAGER::vf14  (sub_82395970)          ← código do jogo
  └─ XAvatarInitialize(0, 0, 5, 0, 0)  (sub_825EEE50, lib XAVATAR)
       ├─ sub_825EF258 → sub_825F62D8 → LDICreateDecompression
       └─ XamAvatarInitialize(4, …)               ← runtime retorna falha
  se falhar: this->vf16(3, 0)  → sub_8241AC40 = `blr` (função vazia)
```

Ou seja, com o runtime atual o manager segue em frente sem avatares. Nos testes, o boot não chegou a
chamar nenhuma outra função de avatar (o carregamento deve acontecer depois do "Press Start"/login).
Classes relacionadas: `AVATARMODELMANAGER/MASTER/RESOURCE`, `AVATARMODELCC*`, `AVATARPOSE`, e o shader
`data/art/dxshaders/avatarpose.sha`.

Caminhos possíveis:
1. **Avatar padrão nativo**: hookar `AVATARMODELMANAGER` pra carregar um `BONEDMODEL` da própria engine
   (Cal3D) no lugar do avatar do sistema. Mais trabalho de RE, mas não depende de arquivos do console.
2. **Implementar o XamAvatar\***: o runtime passaria a servir manifest + assets de avatar. Precisa dos
   pacotes de assets de avatar do dashboard (do seu console) e do formato deles; também exige
   implementar `LDI*` (dá pra usar o libmspack que já vem no SDK).
3. Começar com um avatar "aleatório" fixo: `XamAvatarGetMetadataRandom` existe justamente pra NPCs.

## Engine "Tongas" (Wanako Games)

- Caminho do build original: `c:\production\doritos\tongas\src\tongas\...`.
- Padrão `XXXMANAGER` / `XXXMASTER` / `XXXRESOURCE` pra cada tipo de objeto; sufixo `XA` = implementação Xbox
  (`KERNELXA`, `GAMEXA`, `NETMANXA`…). Animação com **Cal3D** (`CalMixer`, `CalAnimation`…).
- **Lua embutido** (lua.org), com função de log `tlog(...)` e metatables `___TongasMetatable`.
  Scripts ficam embutidos nos objetos (campos `OnActivateScript`, `OnDeath` etc. nos templates `.wbr`).
- Shaders HLSL em texto dentro do pak (`*.shader_*.txt`, `.fxh`, `.h`), compilados em runtime pela D3DX.
- O jogo tenta abrir `game:\data\templates\`, `game:\data\sound\...` soltos antes de usar o pak →
  provável suporte a override por arquivos soltos (testar copiando arquivos extraídos pra `assets/data/...`).

### Formato do `data.pak` (`tongas_pack_v30000`)

Little-endian. Cabeçalho de 0x26 bytes: magic (18), `u32 count` (1612), `u32 toc_size`, `u32 0x18000`,
`u32 0x244`, `u32 1`. Depois a TOC: `{u32 len; char nome[len]; u32 offset; u32 tamanho; u32 flags}`.
`flags & 1` = LZMA "alone" (props `5D`, dicionário 8 MB, `u64` tamanho). `tools/pak_extract.py` extrai tudo
(88,7 MB em `dumps/pak_extracted/`). Extensões: `.jpg` 386, `.txt` 273, `.wbm` 183 (mapas), `.rvm` 153,
`.caf` 106 (animações Cal3D), `.wav` 89, `.png` 82, `.face` 81, `.wbr` 56 (templates), `.ogg` 44…

## Boot observado (Linux, Vulkan por software/lavapipe, sem input)

1. ~1 s: inicialização (XAudio2, notificações XAM, XMP), leitura do `data.pak`.
2. Logo Microsoft Game Studios → Snackstrong Productions → Behaviour.
3. Cena 3D do menu (estúdio de TV com telão do Doritos). No lavapipe sai estourada de branco; **no Windows
   com GPU real (D3D12) renderiza certo** — era limitação do Vulkan por software.
4. Sem crash em 3 minutos de execução. Um aviso do runtime: `Guest thread 'Main XThread' entry 823E1790
   still running after 2000 ms` (normal durante o load) e `no mount covers 'ShaderDumpxe:\CompareBackEnds'`
   (caminho de debug da engine, inofensivo).

## Primeiro teste no Windows (2026-12-05)

- SDK compilado com o Clang 22.1.3 do VS 2026; projeto em Release.
- Menu 3D renderiza corretamente com D3D12. Duas execuções de ~90 s sem crash.
- Avisos no log: `Recovered stale physical page protection` (runtime, inofensivo), `indirect buffer failed to
  execute a packet` (só no encerramento), `ShaderDumpxe:\CompareBackEnds` (caminho de debug da engine).
- Nenhuma chamada de avatar/login apareceu ainda — próximo teste é passar do "Press Start".

## Mapa da lib XAVATAR (estática, recompilada) e de quem a usa

| Função da lib (nome provável) | Endereço | Import do XAM que chama | Chamada pelo jogo em |
|---|---|---|---|
| XAvatarInitialize | `sub_825EEE50` | XamAvatarInitialize, LDICreateDecompression | `sub_82395970` (AVATARMODELMANAGER::vf14) |
| (carrega animações padrão no init) | `sub_825F0638` → `sub_825EF460` → `sub_825F6FC0` → `sub_825F6EE0` | XamAvatarLoadAnimation | dentro do XAvatarInitialize |
| XAvatarGetMetadataLocalUser | `sub_825EEFC8` | XamAvatarGetManifestLocalUser | `sub_82395B30` |
| XAvatarGetMetadataRandom | `sub_825EF060` | XamAvatarGetMetadataRandom | `sub_82395B30` |
| XAvatarGetMetadataSignedOutProfileCount | `sub_825EF108` | XamAvatarGetMetadataSignedOutProfileCount | `sub_82395B30` |
| XAvatarGetMetadataSignedOutProfile | `sub_825EF158` | XamAvatarGetMetadataSignedOutProfile | `sub_82395B30` |
| XAvatarGetAssetsResultSize | `sub_825EEC88` | XamAvatarGetAssetsResultSize | `sub_82394600` |
| XAvatarGetAssets | `sub_825EECD8` | XamAvatarGetAssets | `sub_82394600` ← `sub_82394070` |
| XAvatarShutdown | `sub_825EEDD0` | XamAvatarShutdown | `sub_82395AB8` ← AVATARMODEL(CC)MANAGER::vf9 |

O lado do jogo fica todo em `0x82393C50–0x82396518`. `sub_82395B30` escolhe de onde vem o avatar
(usuário logado, aleatório ou perfil deslogado) e é chamada por `sub_82394388` e `sub_82396518`.

Teste no Windows (09:40): perfil logado automaticamente pelo runtime, gameplay carregou, mas nenhuma
função XamAvatar* foi chamada além do init — com o XAvatarInitialize falhando, a lib não segue adiante.

Ponto-chave: como o parser e o renderizador de avatar são código do próprio jogo (recompilado), o runtime
só precisa entregar os DADOS originais: sucesso no init, o manifest do avatar, os binários dos assets,
as animações padrão e a descompressão LDI (LZX). O formato dos assets não precisa ser entendido por nós.

## Perfil do usuário e manifest do avatar (2026-12-05)

- Perfil `E000XXXXXXXXXXXX` (STFS CON, content type 0x10000, pacote "male"), extraído em
  `dumps/console_hdd/perfil_E000XXXXXXXXXXXX/` (279 arquivos: Account, PEC, FFFE07D1.gpd, GPDs dos jogos...).
  A pasta `AvatarAssets` do perfil está vazia.
- **Manifest do avatar** = configuração `0x63E80044` do `FFFE07D1.gpd` (XDBF, namespace 3 = settings),
  binária de 1000 bytes (0x3E8, que é o próprio tamanho codificado no ID). Salvo em
  `dumps/console_hdd/avatar_manifest_63E80044.bin`. Layout observado:
  - `0x000`: 3 words (`00000000 bf000000 3f000000` — dois floats -0.5 / 0.5, provável altura/peso)
  - `0x010…`: componentes de 0x20 bytes: `u32 máscara do slot`, `u16 id do asset`, `u16 ?`, `8 bytes c1c8f109a19cb2e0`
    (sufixo comum = assets padrão do sistema), mais um campo de máscara repetido
  - `0x0FC…0x11F`: cores ARGB (pele, cabelo, lábios, olhos, sobrancelhas…)
  - `0x120…` e `0x300…`: segunda lista de componentes (corpo/roupas)
  - `0x380`: XUID do dono (`E000XXXXXXXXXXXX`)
- Os assets referenciados são todos itens padrão → vêm do pacote base de avatar do sistema, que segundo a
  ConsoleMods fica na partição **SysExt** ("criada para guardar arquivos de sistema do Kinect e dos Avatares").
- `dumps/xbox stuff/system item/*` são caches do dashboard (Bookmarks, ContentCache, InGameAccessTimes,
  JanusDatastore, XlfsUploadCache) — nada de avatar.

## Referência: Kixenia (fork do Xenia Edge, BSD) — avatares

Repositório `davicarlos/kixenia` (commit 20743b2, 2026-12-05). Implementa a maior parte do XamAvatar*
com base no xam 17559 (comentários citam endereços do xam): `src/xenia/kernel/xam/xam_avatar.cc` (743 linhas),
`xam_avatar_assets.cc` (3355 linhas), `src/xenia/kernel/util/avatar_*.h`, testes e um editor de avatar.

- `XamAvatarInitialize` → sucesso (no console sempre funciona; alguns jogos quebram depois se falhar).
- `XamAvatarGetManifestLocalUser` → lê `XPROFILE_GAMERCARD_AVATAR_INFO_1` do perfil (`0x63E80044` no nosso GPD);
  sem avatar, gera um aleatório.
- `XamAvatarGetAssets` → monta o resultado que o "avatar app" do xam montaria (cabeçalho por componente +
  recursos de GPU; tamanhos por bit da máscara de componentes). Cada peça é um arquivo STRB com malhas,
  texturas e seams bit-packed, comprimido em LZX.
- Fonte das peças: `game:\AvatarAssetPack` (pacote que jogos de disco trazem; `AvatarAssetPack.toc` versão 2)
  ou o pacote do sistema `$SystemUpdate/FFFE07DF00000002` da atualização do 360 (versão 3, com mais peças,
  incluindo props e **animações**).
- `XamAvatarLoadAnimation` → carrega animações pelo asset id de 16 bytes (máscara 0x400000).
- Plano: portar essa parte pros hooks do nosso projeto (`REX_EXPORT` sobre `__imp__XamAvatar*`) e implementar
  `LDI*` com o libmspack do SDK.

## NAND do console (Corona 4GB, dump de 2012-12)

`dumps/xbox stuff/Corona_….bin` (0x3180000 bytes, sem ECC). **Contém a keyvault do console — não publicar.**
Arquivos XEX2 achados (dashboard 2.0.13599): bootanim.dll, CreateProfile.dll, dash.exe (FFFE07D1),
deviceselector.dll, GamerProfile.dll, hud.dll, MfgBootLauncher.exe, MiniMediaPlayer.dll, signin.dll,
updater.dll, vk.dll, xamc.dll, XIMECORE.dll, mais alguns módulos sem nome e patches delta (comp=3).
Nenhum sinal de assets de avatar (nem strings "Avatar"/"AvatarAssetPack"): o dump cobre só a área de
sistema de ~48 MB, não as partições do armazenamento de 4 GB. Pacote de avatar continua tendo que vir do
disco (`AvatarAssetPack`) ou da atualização do sistema (`FFFE07DF00000002`).

## Pacote de avatar do sistema — CONFIRMADO (2026-12-05)

`$SystemUpdate/FFFE07DF00000002` da atualização 17559 = PIRS "AvatarAsset" (title FFFE07DF, tipo 0x8000),
2 arquivos: `AvatarAssetPack.toc` (14,6 MB, **versão 3**, GUID `580A07D6-4BCD-40BE-BF37-254BE826FB0B`) e
`AvatarAssetPackLegacyV1.toc` (1,25 MB, versão 2). Extraído em `dumps/console_hdd/sys_FFFE07DF00000002/`.

TOC v3: cabeçalho 0x30, contagem em +0x1C (1282 entradas), entradas de 0x10C bytes, `{início, tamanho}` em +0x104
(offsets dentro do próprio .toc). ID de item padrão = `u32 máscara | u16 índice | u16 tipo de corpo` + `c1c8f109a19cb2e0`;
a máscara da entrada tem que bater com a do ID.

- **Todas as 12 peças distintas do manifest do usuário estão presentes** (máscaras 0x1, 0x2, 0x4, 0x8, 0x10, 0x20,
  0x2000, 0x4000, 0x8000, 0x80000, 0x100000, 0x200000).
- **As 16 animações padrão da tabela do jogo (0x8205CE14) estão presentes** (máscara 0x400000).

## Porte dos avatares (2026-12-05)

`src/avatar/`: `xam_avatar_exports.cpp` (REX_EXPORT de XamAvatarInitialize, Shutdown, GetManifestLocalUser,
GetAssetsResultSize, GetAssets, LoadAnimation, GetMetadataRandom, GetMetadataSignedOutProfile(Count) e LDI*),
`xam_avatar_assets.cpp` (Kixenia, sem a parte de UI do emulador e sem itens instalados 0x9000),
`lzx_frame.*`, `texture_address.h`, `util/`, `xe_compat.h` (Xenia → ReXGlue) e libmspack (lzxd).
- Memória do guest: `REX_RUNTIME()->GetGuestHeap()` é o `GuestAddressSpace` (TranslateVirtual/LookupHeap públicos).
- XOVERLAPPED: `rex::AppInterfaces::Get<rex::kernel::IOverlappedDispatcher>()->Complete(...)`.
- Teste no Linux (lavapipe): init OK (versão 4, coordenadas 0), TOC v3 carregada, manifest do usuário lido,
  16 avatares montados por GetAssets (máscara 0x1FFF) sem erro — o do jogador + aleatórios do menu —, jogo chegou
  à seleção de fases sem crash. Confirmação visual na gameplay pendente (precisa de GPU real).
- **2026-12-05 11:35 — confirmado no Windows (D3D12):** o avatar do perfil aparece e anima na gameplay.
  Log limpo: init, manifest do usuário 0, 16 GetAssets = 0, nenhum aviso de avatar. `XamAvatarLoadAnimation`
  não foi chamado nessa sessão — as animações de gameplay são as Cal3D do próprio jogo (`art/_avatar/*.caf`).

## Save do progresso (2026-12-06)

O jogo só grava o progresso no menu principal: o script do menu chama o nativo `WritePendingProfiles`, que
grava cada jogador logado com a flag "progresso mudou" ligada. Quem jogava fase atrás de fase sem voltar ao menu
e fechava o jogo perdia tudo desde a última volta ao menu.

`src/autosave.cpp` faz essa mesma gravação 5 segundos depois de a função de resultado ligar a flag (depois da
comemoração do avatar, com o resultado na tela), ou antes, quando o jogador sai do resultado: antes dos nativos
`SetLvlConfNextLevel` (próxima fase), `SetLvlConfReplay` (jogar de novo) e `SetLvlConfTrack` (fase escolhida na
lista). Se o perfil já tem uma gravação em andamento, espera ela terminar no tick do perfil e tenta de novo; se
essa gravação desligou a flag, o progresso já foi junto e não há mais nada a fazer.

Só gravar ao sair do resultado não bastava: quem fecha o jogo na tela de resultado (o teste de 2026-12-07)
perdia a corrida.

| | Update (0.0.2.2) | Original (0.0.0.2) |
|---|---|---|
| `SetLvlConfNextLevel` (GUIXA) | `sub_829DB2B0` (slot 0x1BC) | `sub_821A3368` (slot 0x1B4) |
| `SetLvlConfReplay` | `sub_829DB250` (0x1C0) | `sub_821A33C8` (0x1B8) |
| `SetLvlConfTrack` | `sub_829DCF18` (0x1C8) | `sub_821A35D8` (0x1C0) |
| `WritePendingProfiles` | `sub_829DBCF0` (0x27C) | `sub_821A1FD0` (0x26C) |
| Grava um jogador (o que `WritePendingProfiles` chama) | `sub_8297BE00` | `sub_82231BF0` |
| Tick do perfil (slot 0x20 do objeto em `+1096`, roda todo frame) | `sub_8297D6E8` | `sub_822317D0` |
| Resultado da corrida local (GAMEXA vf 0xA8, roda todo frame) | `sub_829D2880` | `sub_821B2518` |
| Resultado da corrida via NETMANXA (vf 0xCC) | `sub_82987048` | `sub_8222D0F8` |
| Array dos 4 objetos de jogador | `[0x82C047A0]` | `[0x82B5CAA4]` |
| Flag "progresso mudou" (byte) | `+5708` | `+2572` |
| Gravações assíncronas do perfil em andamento (0 = parado) | `+2148`, `+2156` | `+2152` |
| Estado do save `dcc_game_progress` (0 = parado) | `+14376` | — |

- Logado: vtable slot 1 do objeto em `+1096`. A flag é ligada pelas duas funções de resultado quando o melhor
  tempo de uma fase melhora (`sub_8297BA18(jogador, fase, tempo)` no update). Quem desliga é o próprio jogo,
  quando a gravação das profile settings termina bem: o poll `sub_8295E730` chama o slot 0x1C
  (`sub_8297ABB8`), que zera `+5708`. Só `sub_8297BE00` faz essa gravação (slot 0x14, `sub_8295DD18`, 152 bytes).
- Nativos da UI: a tabela de nomes fica em `0x82B43A58` no update (32 bytes por entrada); o ponteiro em `+16` é
  preenchido no boot e aponta para um thunk de vcall (`lwz r12,0(r4); lwz r11,slot(r12)`) da vtable de GUIXA
  (`0x8214CEB4` no update, `0x8213BB34` no original). Ex. no update: `IsDLCLoaded` 0x2E0, `HasDlc` 0x2E4,
  `SaveOverwrite` 0x318. Os slots do original ficam 2 antes até `SetLvlConfTrack` (o update incluiu
  `ContinueWithoutSave` e `TryAgainToSaveSettings` antes deles) e 4 antes em `WritePendingProfiles`.
- Teste no container (update): com a flag ligada na seleção de fases, apertar A em uma fase gravou
  `dcc_game_progress` e as profile settings antes de a fase carregar; com uma gravação em andamento, o save
  esperou ela terminar e gravou logo depois. Próxima fase e jogar de novo usam o mesmo caminho, mas não deu
  para terminar uma fase no container para testar.
- No primeiro teste no Windows, uma gravação do próprio jogo começou no mesmo frame do A na tela de resultado
  (o `63E83FFF` e o `dcc_game_progress` foram gravados nesse instante).

## Prêmios de avatar do update (2026-12-07)

- `update/AvatarAwards` é um pacote PIRS (tipo 0x00000002) com dois pacotes LIVE de item de avatar (tipo 0x9000),
  cada um com `asset_V2.bin` (um STRB) e `icon.png`. O header de cada um traz o asset ID e o nome:
  - `000010000001E193C0E14BAA58410A71` "DACC Helicopter": prop (máscara 0x1000), prêmio 1.
  - `00000040000221C3C168AD7F58410A71` "DACC Union Jack Hat": chapéu (0x40), prêmio 2.
  - Formato do ID: máscara, número do prêmio (bytes 4–5), fonte 1 no nibble baixo do byte 6 (item de título),
    corpos no nibble baixo do byte 7 (3 = os dois), title ID nos últimos 4 bytes.
- O jogo dá o prêmio com a cópia estática de `XUserAwardAvatarAssets` em `sub_82263E10(count, assets,
  overlapped)`: `XMsgStartIORequest(0xFB, 0xB0071, {count, assets}, 8)`, com entradas `XUSER_AVATARASSET
  {índice do usuário, número do prêmio}` (montadas em `+14308` do jogador). O ReXGlue responde à mensagem
  0xB0071 sem fazer nada (stub).
- Quem chama:
  - `sub_829D2880` (resultado da corrida): fase 104 com tempo no mapa `+2556` → prêmio 1; fase 109 → prêmio 2.
    Pelas descrições do SPA ("Finish Las Vegas levels" / "Finish London levels") e pela ordem dos temas, 100–104
    são Las Vegas 1–5 e 105–109 Londres 1–5. Esse trecho só roda sob condições que não foram todas lidas.
  - `sub_8297A798(jogador, prêmio)`: pula se `[0x82C41160]+4 == 0` com o byte `+0` ligado, ou se `+14276 != 1`
    (`0` enquanto um prêmio está em andamento; o update da GUIXA, `sub_829E0568`, volta para `1`).
  - Nativos `AwardHelicopter` (slot 0x2E8, `sub_829DA208` → `sub_829D6D20`) e `AwardLondonHat` (0x2EC,
    `sub_829DA1B0` → `sub_829D6C30`), que dão o prêmio a cada jogador logado com `+14276 == 1`.
- O port: `src/avatar/avatar_awards.cpp` lê os pacotes no início (abre o PIRS com `IFileSystemFactory`, extrai
  para uma pasta temporária e abre cada item), guarda os prêmios por perfil em `avatar_awards.txt`
  (hook em `sub_82263E10`, só para o usuário 0), e `FindInstalledAsset` devolve o STRB do item pelo asset ID.
  Como no primeiro teste no Windows o prêmio não veio ao jogar Londres 5, o port também faz a mesma verificação
  do jogo sobre o progresso do jogador 1 (hook em `sub_8297C668`, mais ou menos uma vez por segundo): tempo em
  104 dá o helicóptero, tempo em 109 dá o chapéu, mesmo para fases terminadas antes.
  O editor lista os prêmios do perfil primeiro em *Headwear* e *Props*; as cores vêm do bloco 7 do STRB
  (`PartColorChoicesOf`).
- Teste no container: os dois prêmios dados pelo `sub_82263E10` do jogo ficaram no perfil, apareceram no editor
  com miniatura, o chapéu e o helicóptero renderizaram no avatar, e na fase o avatar do jogo usou o chapéu. Um
  tempo gravado em 109 com `sub_8297BA18` deu o chapéu em alguns segundos.

## O guia do port (2026-12-07)

- **Botão Guide**: o ReXGlue esconde o Guide (0x0400) do jogo com `hid.guide_button = false`. O port liga a opção
  na camada do título e tira o bit de volta nas leituras do jogo (`XInputGetState`/`Ex`, `src/ui/game_pad.cpp`),
  então só o port vê o botão, como no console. O guia e o editor leem o controle do jogador 1 nas próprias
  leituras do jogo, que continuam com o guia aberto (visto nos menus). O port não lê o input por conta própria:
  uma leitura (`IInputSystem::GetState`) segura o input enquanto espera a thread da UI, onde o driver SDL bombeia
  os eventos. Uma thread do port que lia o controle travou com a tela "Quem vai jogar?" (que lê pela thread da UI)
  e no fechamento do jogo (a thread da UI esperava a do port terminar).
- **Bateria do controle**: o SDK não dá o nível da bateria, então o port pergunta ao SDL3 (o mesmo DLL que o
  driver de entrada do SDK usa): o gamepad do jogador 1 é o de mesmo fabricante e produto do `GetPadInfo(0)`
  (com o índice de jogador 0 do SDL na frente), e `SDL_GetGamepadPowerInfo` dá o estado e a porcentagem. O ícone
  aparece só com o controle na bateria (`SDL_POWERSTATE_ON_BATTERY`); no cabo, carregando ou não, ele some, como
  no console. A pergunta é feita nas leituras de controle do próprio jogo, a cada 3 s, e só com o guia aberto.
- **Fechar o jogo**: o `AchievementManager` vai embora quando o `TitleApp::OnStop` descarrega o jogo, então o
  ouvinte de conquistas do guia sai antes (`DccApp::OnStop` chama `guide::Detach`; `OnTitleExit`, quando o jogo
  sai sozinho e pode ser reiniciado, chama `guide::Release`). Solto depois, ele lia memória liberada
  (ACCESS_VIOLATION em `rexxam.dll` ao fechar).
- **XN_SYS_UI** (notificação 0x00000009): o port manda `1` quando o guia abre e `0` quando fecha
  (`TitleRuntime::GetNotificationBroadcaster()`), como o XAM faz com o guia do console; o jogo decide se pausa.
  Se o guia some sem fechar (overlay escondido por fora), o aviso de conquista percebe que passou um frame sem o
  guia e manda o `0`.
- **F1**: o overlay `guide` (tecla `ui.bind.guide`) nunca aparece; o `OnToggle` dele abre ou fecha o guia de
  verdade (`guide_menu`, sem tecla) com a animação. Assim o F1 não esconde o guia de uma vez sem o `XN_SYS_UI 0`.
- **Conquistas**: a lista vem do `IAchievementManager` (estado com `IsUnlocked`/`GetUnlockTime`, porque o
  `unlocked` da lista não é atualizado). As figuras vêm do XDBF do jogo: a seção `58410A71` do módulo
  (`ILoadedModule::GetSection`), aberta com `IFileSystemFactory::OpenXDBF`, entrada `kImage` com o `image_id`
  (PNG 64x64). O aviso de conquista usa `RegisterNotificationCallback`; o toast do SDK fica fora da tela
  (`Style::metrics.toast_padding` só é usado por ele).
- **Sons**: o pacote `$SystemUpdate/su20076000_00000000` (PIRS, tipo 0xB0000, "System Update") tem os arquivos
  da flash. O `$flash_xam.xex` e o `$flash_hud.xex` são XEX2 retail com LZX; na imagem (base 0x82000000) há
  pacotes de recurso XUIZ: `"XUIZ"`, tamanho do diretório em +0x10 (u32), quantidade em +0x14 (u16), entradas
  `{tamanho u32, offset u32, tamanho do nome u8, nome}` a partir de +0x16, dados em +0x16 + diretório.
  - xam: `HUD_open`/`HUD_close` no pacote em 0x5F4480; `btn_Focus`, `btn_Select`, `btn_Back`,
    `btn_InactiveFocus`, `btn_InactiveSelect`, `tab_Switch` em 0x5BD980; `NotifyPopup` (o "pop" da conquista)
    em 0x5B3D80.
  - hud: `BladeOpen` e `BladeSwitch_1` a `_4` em 0x20000.
  - Os `.xma` são RIFF com XMA1 (formato 0x165), mono, 44,1 kHz. `tools/prepare_sounds.py` decodifica com PyAV ou
    ffmpeg para WAV; o port lê os WAV, reamostra para 48 kHz e mistura num stream próprio do `IAudioSystem`
    (o jogo já tem os dele), aberto só enquanto toca.
- Teste no container (Xvfb, teclado): o guia abre pelo F1 e pelo Guide (via `hid.keybind_guide`), troca de
  lâmina, mostra as conquistas com as figuras do XDBF e o detalhe, muda configurações, pede confirmação para
  sair, e o aviso de conquista aparece por cima. O jogo continuou desenhando e lendo o controle com o `XN_SYS_UI`
  ligado. Não deu
  para testar um controle de verdade (o teclado como controle fica neutro com o overlay aberto) nem se o jogo
  pausa numa corrida.

## Imagens do jogador (2026-12-08)

- **As 13 do console** estão no `$flash_xam.xex` (o mesmo do pacote `su20076000_00000000` dos sons), no pacote
  XUIZ do recurso `shrdres` (0x5BD980 na imagem): `64_fffe07d10002000N0001000N.png` (64x64) e
  `32_...png` (32x32), N de 0 a 0xC. A dashboard (`dash.xex`) não tem outras: lá só há ícones de interface.
- **A chave** é o que o perfil guarda no setting `0x4064000F` (XPROFILE_GAMERCARD_PICTURE_KEY, texto UTF-16 em
  +0x18 da entrada, tamanho em +0x10): title ID + ID da imagem grande (`0002xxxx`) + ID da pequena (`0001xxxx`).
  O `FFFE07D1.gpd` do perfil também tem a imagem em uso como imagem `0x8000` (PNG 64x64). O perfil do dump usa a
  `fffe07d10002000700010007`. `tools/import_profile.py` copia as duas coisas para o perfil.
- **As 2 do jogo**: o XDBF do jogo tem as imagens `0x1000D`/`0x2000D` (a logo) e `0x1000E`/`0x2000E` (a
  galinha), as mesmas no original e no update. O jogo dá as duas juntas: `sub_829DF810` (slot 100 de uma vtable de
  204 entradas em 0x8214CEB4 no update, sem RTTI) confere o jogador (índice 0 a 3, logado, flag em +5672), loga
  `AWARDING_PICTURES` e chama `sub_8297A850`, que põe 13 e 14 numa fila em +14252 do jogador. `sub_8297D4E0`
  esvazia a fila chamando `sub_82264220` (XUserAwardGamerPicture, mesmo endereço nas duas versões), que vira
  `XamWriteGamerTile(usuário, 0, 0x20000|id, 0x10000|id, 1, overlapped)`. No Windows (2026-12-08) o jogo deu as
  duas uns 30 s depois de abrir, logo depois de escolher o perfil e carregar o save: é o prêmio por jogar, e ele
  chama de novo toda vez que o jogo abre (o port só guarda e avisa na primeira).
- O `XamWriteGamerTile` do ReXGlue não faz nada; o port troca a export (`REX_EXPORT`) e guarda a imagem no perfil
  do jogador 1 (`gamerpics.txt`), com o aviso no estilo do guia. A escolha do perfil fica em `gamerpic.txt` com
  uma cópia em `gamerpic.png`, para a tela "Quem vai jogar?" mostrar antes do jogo rodar.
- Teste no container: o seletor no guia (Home → Imagem do jogador) mostra o avatar, as 13 do console e as 2 do
  jogo trancadas; escolher grava o perfil e troca a imagem em cima do guia e no card do perfil. Um prêmio
  simulado (chamando o `Award` do port, não o jogo) mostrou o aviso e destrancou a logo. No Windows o jogo deu
  as duas de verdade, com os avisos.

## Os dois title updates (2026-12-17)

O jogo teve dois title updates, e o port aceita os dois (issue #7: quem tinha o primeiro via o jogo recusar).
Os nomes dos pacotes vão ao contrário da ordem:

| Pacote (em `000B0000`) | XEX depois do patch | Conquistas | O que muda |
|---|---|---|---|
| `tu00000002_00000000` | 0.0.1.2 (primeiro) | 12 | Save em arquivo, prêmios de avatar, DLC City Lights |
| `tu00000001_00000000` | 0.0.2.2 (segundo) | 15 | O mesmo, mais as 3 conquistas da City Lights |

- O `patch.pak` dos dois é idêntico byte a byte, e os dois trazem os mesmos dois prêmios de avatar (o
  `AvatarAwards` muda só nos bytes do pacote). O layout do `.data` é o mesmo: o array dos jogadores fica em
  `[0x82C047A0]` e os offsets dos objetos (flag de progresso em `+5708` etc.) são iguais, então o
  `kLayout` do `src/autosave.cpp` serve aos dois.
- **Qual versão um update gera**: o `default.xexp` é um XEX delta, e o header opcional `0x000005FF` (delta
  descriptor) traz a versão de destino em `+4` e a de origem em `+8`. A versão do `default.xex` vem do execution
  info (`0x00040006`, `+4`). `launcher/py/nacho_setup.py` lê as duas (`title_update_target`, `xex_version`) e
  aplica o mais novo que tiver, sempre a partir do original (`default.base.xex`).
- **Como os endereços do 0.0.2.2 viraram os do 0.0.1.2**: hash das instruções de cada função do `.pdata`,
  mascarando o que muda de lugar entre os dois executáveis (os deslocamentos de `bl`, os imediatos de `lis` e os
  deslocamentos baseados neles); para as funções fora do `.pdata`, busca do padrão de bytes; e para as que
  sobravam ambíguas, os vizinhos na mesma vtable. Ferramentas e imagens fora do repositório (`xexmap.py`,
  `pdata.py`, `match.py`).

| | 0.0.2.2 | 0.0.1.2 |
|---|---|---|
| Resultado da corrida local | `sub_829D2880` | `sub_829D24A0` |
| Resultado via NETMANXA | `sub_82987048` | `sub_82986E80` |
| `SetLvlConfNextLevel` | `sub_829DB2B0` | `sub_829DAE28` |
| `SetLvlConfReplay` | `sub_829DB250` | `sub_829DADC8` |
| `SetLvlConfTrack` | `sub_829DCF18` | `sub_829DCA90` |
| Tick do perfil | `sub_8297D6E8` | `sub_8297D520` |
| Grava um jogador | `sub_8297BE00` | `sub_8297BC38` |
| Update do jogador (prêmios de avatar) | `sub_8297C668` | `sub_8297C4A0` |
| `XUserAwardAvatarAssets` | `sub_82263E10` | `sub_82264390` |
| `XInputGetState` | `sub_822643E8` | `sub_82264968` |
| `XInputGetStateEx` | `sub_822643E0` | `sub_82264960` |
| `XInputGetKeystroke` | `sub_822644C0` | `sub_82264A40` |
| Busca no mapa (`sub_821B0780`) | igual | igual |
| Switch sem limite (o do manifest) | `0x82771EE4` | `0x8277215C` (+0x278, e os labels também) |

- Cada versão tem o próprio manifest e o próprio código gerado: `dcc_manifest.toml` → `generated/default`,
  `dcc_tu1_manifest.toml` → `generated/tu1`, `dcc_tu_manifest.toml` → `generated/tu`. O CMake escolhe pela versão
  do `assets/default.xex` (`DCC_TITLE_UPDATE` = 0, 1 ou 2) e o código do port escolhe os endereços pelos `#if`.
- Teste no container com o 0.0.1.2: codegen, as 181 compilações e o link passaram; o jogo abriu até a intro da
  Microsoft Game Studios com o `patch.pak` montado, a City Lights instalada e os dois prêmios carregados.

## Vídeo e as pastas do jogo (2026-12-19)

- **O caminho dos render targets** no D3D12 do SDK, quando ninguém escolhe, é ROV (`kPixelShaderInterlock`, o
  EDRAM emulado nos shaders) nas placas Intel e RTV (os render targets da própria placa) nas outras
  (`src/gpu/xenos/d3d12/render_target_cache.cpp`). No teste com a Intel HD 530 o jogo rodou a 9–11 fps. O
  `gpu.d3d12.render_target_path` é `kInitOnly`, então o guia não pode mudar com o jogo aberto: o port tem as
  suas próprias `video.render_path` e `video.graphics_api` (`kRequiresRestart`, salvas no `dcc.toml`), e quando
  o `dcc.toml` é lido no começo elas passam o valor para `gpu.d3d12.render_target_path` (`rtv`/`rov`),
  `gpu.vulkan.render_target_path` (`fbo`/`fsi`) e `gpu.driver` na camada de título. O que o `dcc.toml` ou a linha
  de comando derem direto para essas continua valendo mais.
- **O modo de vídeo que o jogo vê**: o jogo chama `VdQueryVideoMode`, `XGetVideoMode` e
  `VdGetCurrentDisplayInformation`. No SDK, quando `ui.video_mode_*` estão no padrão, o tamanho vem de
  `ui.resolution` ou do tamanho da janela, então mudar a resolução da janela mudaria o que o jogo vê. O port fixa
  `ui.video_mode_width/height` em 1280x720 (o que um console em 720p informa) na camada de título; a resolução
  do guia muda só a janela ou a tela cheia exclusiva, e a nitidez vem da resolução de renderização
  (`gpu.resolution_scale_x/y`). No Vulkan o SDK avisa que a escala é experimental e que este jogo apresenta de
  um resolve sem escala.
- **As pastas**: o `app.root` do SDK é a pasta do executável, então os saves (`user/`), o `dcc.toml` e os logs
  ficavam em `out/build/win-amd64/Release/`, dentro do build que o *Compilar do zero* apaga. No `OnConfigure` o
  port procura a pasta do port acima do executável (a que tem `CMakePresets.json` e `launcher/`), move para lá o
  `user/` e o `dcc.toml` de uma versão anterior (se o `user/` não sair do lugar, o jogo continua usando o antigo)
  e muda o `app.root` para ela. Os logs do jogo vão para `logs/`, junto dos do launcher, com
  `log.folder_budget` de 20 MB (o SDK só apaga os `dcc_*.log`).

## Teclado (2026-12-20)

- O SDK já tem o teclado como controle (`hid.mnk_mode`, desligado por padrão), com uma configuração por botão
  (`hid.keybind_a`, `hid.keybind_lstick_up` etc., listas de teclas separadas por vírgula) e o jogador 1
  recebendo o teclado junto do primeiro controle de verdade (`AssignUsers`: os dispositivos sintéticos vão para o
  usuário 0). O que faltava para um jogo de plataforma: o SDK só aceitava uma tecla quando os modificadores
  segurados eram exatamente os do atalho, e recusava Shift, Ctrl ou Alt sozinhos. Correr no Shift não dava, e
  segurar Shift travava o Espaço. O patch 0003 do SDK aceita os três sozinhos numa ligação de teclas (um atalho
  da UI continua precisando de uma tecla junto) e deixa um atalho valer com os modificadores dele segurados,
  com outros segurados ou não.
- Os botões do jogo, pelo que o jogador conhece: A pula, RT corre, o analógico para baixo agacha, Start pausa
  (Back provavelmente volta ao checkpoint). As ações do motor aparecem como `input/jump`, `input/run`,
  `input/slide`, `input/slidewithstick`, `input/restartchunk` e `input/pause` nas mensagens de erro do executável;
  o mapa delas para os botões está no código, não no `data.pak`.
- Teste no container: com R (Back) e Q (Y) segurados, e com Shift ligado ao Back segurado junto do Q, o atalho
  Back + Y que o port vê nas leituras de XInput do jogo abriu o editor de avatar, então o teclado chega no jogo
  pelo mesmo caminho do controle.
- As telas do port (guia, editor, "Quem vai jogar?") leem as teclas como teclas: enquanto uma tecla está
  segurada, e por 0,3 s depois, elas ignoram o controle, que com o teclado ligado mostraria a mesma tecla como
  botão (um nome digitado com Espaço não vira o A).
