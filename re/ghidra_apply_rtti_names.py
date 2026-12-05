# Aplica os nomes de classe recuperados do RTTI (vtable_slots.tsv) no Ghidra.
# Funciona em Jython (Ghidra clássico) e PyGhidra.
#
# Uso: carregue dumps/default_image.bin (gerado por tools/xex_unpack.py) como "Raw Binary", linguagem
#      PowerPC:BE:64:A2ALT-32addr (ou PowerPC:BE:32:default), base 0x82000000,
#      ou abra o default.xex com o loader XEXLoaderWV. Depois rode este script
#      e aponte pro vtable_slots.tsv.
#
# @category DCC
# @runtime Jython

from ghidra.program.model.symbol import SourceType


def clean(name):
    out = []
    for ch in name:
        out.append(ch if (ch.isalnum() or ch == '_') else '_')
    return ''.join(out).strip('_') or 'anon'


tsv = askFile("Selecione re/vtable_slots.tsv", "Abrir")
owners = {}
vtables = {}
with open(tsv.getAbsolutePath()) as fh:
    for i, line in enumerate(fh):
        if i == 0:
            continue
        func, cls, slot, vt = line.rstrip('\n').split('\t')
        owners.setdefault(int(func, 16), []).append((clean(cls), int(slot)))
        vtables[int(vt, 16)] = clean(cls)

st = currentProgram.getSymbolTable()
named = 0
for vt, cls in vtables.items():
    st.createLabel(toAddr(vt), "vtbl_" + cls, SourceType.USER_DEFINED)

for fa, lst in owners.items():
    if len(lst) > 4:          # nops/stubs compartilhados por várias classes
        continue
    cls, slot = lst[0]
    name = "%s__vf%d" % (cls, slot)
    addr = toAddr(fa)
    f = getFunctionAt(addr)
    if f is None:
        f = createFunction(addr, None)
    if f is not None and f.getName().startswith("FUN_"):
        f.setName(name, SourceType.USER_DEFINED)
        if len(lst) > 1:
            f.setComment("Também: " + ", ".join("%s::vf%d" % x for x in lst[1:]))
        named += 1
print("vtables rotuladas: %d, funções renomeadas: %d" % (len(vtables), named))
