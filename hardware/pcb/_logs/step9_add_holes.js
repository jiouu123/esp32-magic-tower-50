const F = 39.37007874015748;
const BH = 92;
const holes = [
  ['H1', 4.0, 4.0],
  ['H2', 86.0, 4.0],
  ['H3', 4.0, 88.0],
  ['H4', 86.0, 88.0],
  ['H5', 28.095, 49.58],
  ['H6', 64.815, 49.58]
];
const dia = 3.2 * F; // 3.2 mm in mil
const out = [];
for (const [num, xm, ym] of holes) {
  const x = xm * F, y = (BH - ym) * F;
  try {
    const pad = await eda.pcb_PrimitivePad.create(12, num, x, y, 0, ['ELLIPSE', dia, dia], '', ['ROUND', dia], 0, 0, 0, false, 0);
    out.push({ num, id: pad && pad.getState_PrimitiveId ? pad.getState_PrimitiveId() : String(pad), x, y, dia });
  } catch (e) {
    out.push({ num, error: String(e && e.message || e) });
  }
}
const saved = await eda.pcb_Document.save();
return { saved, holes: out };
