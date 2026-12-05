// nacho-recomp — hooks do Doritos Crash Course recompilado (ReXGlue)
//
// Toda função gerada tem um símbolo fraco (ex.: sub_82395970) que pode ser
// substituído com REX_HOOK / REX_DETOUR; o corpo original continua acessível
// como __imp__sub_82395970. Docs: rexglue-sdk/docs/site/pages/codegen/hooks.md
//
// As exports de avatar do XAM e a descompressão LDI* ficam em src/avatar/.
// Nomes de classe vêm do RTTI do binário (re/vtable_slots.tsv) e as notas de
// engenharia reversa estão em docs/engenharia-reversa.md.

#include "generated/default/dcc_funcs.h"

#include <rex/ppc/hook.h>

// -----------------------------------------------------------------------------
// Pontos de interesse mapeados
// -----------------------------------------------------------------------------
//
// sub_82395970  AVATARMODELMANAGER::vf14 — init dos avatares do jogo; chama
//               XAvatarInitialize(0, 0, 5, 0, 0) e, se falhar, this->vf16(3, 0)
//               (sub_8241AC40, função vazia).
// sub_825EEE50  XAvatarInitialize (lib estática XAVATAR do XDK 2.0.11626)
// sub_82395B30  escolhe a origem do avatar (usuário logado, aleatório ou perfil
//               deslogado)
// sub_82394600  pede os assets (XAvatarGetAssets) ← sub_82394070
//
// Exemplo de detour pra logar o init dos avatares:
//
// #include <rex/logging/log_category.h>
// REX_DETOUR(sub_825EEE50, u32, (u32 a, u32 b, u32 joints, u32 d, u32 e)) {
//   u32 r = original(a, b, joints, d, e);
//   REXLOG_WARN("XAvatarInitialize({}, {}, {}, {}, {}) = {:08X}", a, b, joints, d, e, r);
//   return r;
// }
