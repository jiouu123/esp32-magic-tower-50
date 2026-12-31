const p = await eda.dmt_Project.getCurrentProjectInfo();
const F = 39.37007874015748;
const BH = 92;
// [x_mm from left, y_mm from top, rotation]
const place = {
  U1T: [60.425, 59.64, 180],
  U1B: [60.425, 82.5, 180],
  LCD1: [46.455, 52.0, 0],
  R1: [50.265, 56.2, 90],
  R2: [47.725, 56.2, 90],
  R3: [57.885, 63.5, 90],
  R4: [60.425, 63.5, 90],
  R5: [62.965, 63.5, 90],
  C1: [59.2, 56.0, 90],
  C2: [62.4, 56.0, 90],
  C3: [12.0, 60.0, 0],
  C4: [12.0, 64.0, 0],
  R6: [6.0, 47.0, 0],
  R7: [12.0, 47.0, 0],
  R8: [18.0, 47.0, 0],
  R9: [24.0, 47.0, 0],
  C5: [6.0, 51.5, 0],
  C6: [12.0, 51.5, 0],
  C7: [18.0, 51.5, 0],
  C8: [24.0, 51.5, 0],
  R10: [69.3, 63.0, 0],
  R11: [74.3, 63.0, 0],
  R12: [80.2, 63.25, 0],
  C9: [69.3, 67.5, 0],
  C10: [74.3, 67.5, 0],
  C11: [79.5, 67.5, 0],
  SW1: [14.5, 71.5, 0],
  SW2: [14.5, 85.0, 0],
  SW3: [6.0, 78.5, 0],
  SW4: [23.0, 78.5, 0],
  SW5: [79.0, 14.0, 0],
  SW6: [79.0, 28.0, 0],
  SW7: [79.0, 42.0, 0]
};
const comps = await eda.pcb_PrimitiveComponent.getAll();
const byRef = {};
for (const c of comps || []) byRef[c.getState_Designator()] = c.getState_PrimitiveId();
const compResult = [];
const fail = [];
const grp = await eda.pcb_Document.beginCommandGroup('place_all');
for (const ref of Object.keys(place)) {
  const id = byRef[ref];
  if (!id) { fail.push(ref + ': not found'); continue; }
  const [xm, ym, rot] = place[ref];
  const tx = xm * F, ty = (BH - ym) * F;
  try {
    const r = await eda.pcb_PrimitiveComponent.modify(id, { x: tx, y: ty, rotation: rot });
    compResult.push({ ref, id, ok: !!r, tx, ty, rot });
  } catch (e) { fail.push(ref + ': ' + String(e && e.message || e)); }
}
await eda.pcb_Document.commitCommandGroup(grp.groupId);
const saved = await eda.pcb_Document.save();

// read back & gather pads
const all = await eda.pcb_PrimitiveComponent.getAll();
const pads = [];
const compsOut = [];
for (const c of all || []) {
  const ref = c.getState_Designator();
  const id = c.getState_PrimitiveId();
  compsOut.push({ ref, id, x: c.getState_X(), y: c.getState_Y(), rot: c.getState_Rotation(), layer: c.getState_Layer() });
  const pins = await eda.pcb_PrimitiveComponent.getAllPinsByPrimitiveId(id);
  for (const pad of pins || []) {
    const g = {};
    for (const k of Object.keys(pad)) {
      if (typeof pad[k] === 'function' && k.startsWith('getState_') && ['getState_X','getState_Y','getState_PadNumber','getState_Net','getState_Layer','getState_Pad','getState_Hole','getState_PrimitiveId','getState_ParentComponentPrimitiveId','getState_Metallization'].includes(k)) {
        try { g[k.replace('getState_', '')] = pad[k](); } catch (e) { g[k] = 'ERR'; }
      }
    }
    pads.push({ ref, ...g });
  }
}
const payload = { saved, fail, comps: compsOut, pads };
try {
  await eda.sys_FileSystem.saveFileToFileSystem('C:/Users/1/Desktop/ai测试/hardware/pcb/_logs/pcb_placed.json', new Blob([JSON.stringify(payload, null, 1)], { type: 'application/json' }), undefined);
} catch (e) { fail.push('saveLog: ' + String(e && e.message || e)); }
return { saved, fail, compCount: compsOut.length, padCount: pads.length, comps: compsOut };

