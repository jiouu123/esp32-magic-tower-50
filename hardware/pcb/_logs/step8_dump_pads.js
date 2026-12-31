const comps = await eda.pcb_PrimitiveComponent.getAll();
const pads = [];
const compsOut = [];
for (const c of comps || []) {
  const ref = c.getState_Designator();
  const id = c.getState_PrimitiveId();
  compsOut.push({ ref, id, x: c.getState_X(), y: c.getState_Y(), rot: c.getState_Rotation(), layer: c.getState_Layer() });
  const pins = await eda.pcb_PrimitiveComponent.getAllPinsByPrimitiveId(id);
  for (const pad of pins || []) {
    let hole = null, padShape = null, expansion = null;
    try { hole = pad.getState_Hole(); padShape = pad.getState_Pad(); expansion = pad.getState_SolderMaskAndPasteMaskExpansion(); } catch (e) {}
    pads.push({
      ref, id,
      num: pad.getState_PadNumber(),
      x: pad.getState_X(), y: pad.getState_Y(),
      rot: pad.getState_Rotation(), layer: pad.getState_Layer(),
      net: pad.getState_Net(), pad: padShape, hole, met: pad.getState_Metallization(), expansion
    });
  }
}
let outline = null;
try {
  const lines = await eda.pcb_PrimitivePolyline.getAll();
  outline = (lines || []).filter(l => l.getState_Layer && l.getState_Layer() === 11).map(l => ({ id: l.getState_PrimitiveId(), layer: l.getState_Layer(), width: l.getState_LineWidth(), poly: l.getState_Polygon ? String(l.getState_Polygon().getSource ? l.getState_Polygon().getSource().join(',') : '') : '' }));
} catch (e) { outline = 'ERR ' + (e && e.message || e); }
const data = { comps: compsOut, padCount: pads.length, pads, outline };
const saved = await eda.sys_FileSystem.saveFileToFileSystem('C:/Users/1/Desktop/ai测试/hardware/pcb/_logs/pcb_pads.json', new Blob([JSON.stringify(data, null, 1)], { type: 'application/json' }), undefined);
return { comps: compsOut.length, padCount: pads.length, saved, outline };
