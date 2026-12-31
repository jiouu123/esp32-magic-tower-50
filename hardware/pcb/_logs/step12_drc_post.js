const log = {};
log.saved = await eda.pcb_Document.save();
let passed = null;
try { passed = await eda.pcb_Drc.check(true, false, false); } catch (e) { log.checkErr = String(e && e.message || e); }
log.passed = passed;
let drc = null;
try { drc = await eda.pcb_Drc.checkDetailed({ includeGroups: true }); } catch (e) { log.detailErr = String(e && e.message || e); }
log.summary = drc ? { state: drc.state, totalCount: drc.totalCount, failedItems: drc.failedItems, groups: drc.groups, violations: (drc.violations || []).length } : null;
if (drc && drc.violations) log.sample = drc.violations.slice(0, 20);
try { log.nets = await eda.pcb_Net.getAllNetsName(); } catch (e) { log.netErr = String(e && e.message || e); }
try {
  const lines = await eda.pcb_PrimitiveLine.getAll();
  const vias = await eda.pcb_PrimitiveVia.getAll();
  log.lineCount = (lines || []).length;
  log.viaCount = (vias || []).length;
  log.linesByLayer = {};
  for (const l of lines || []) { const k = String(l.getState_Layer()); log.linesByLayer[k] = (log.linesByLayer[k] || 0) + 1; }
  const widths = {};
  for (const l of lines || []) { const w = Math.round(l.getState_LineWidth() * 1000) / 1000; widths[w] = (widths[w] || 0) + 1; }
  log.widths = widths;
  if (vias && vias.length) {
    let hmin = 1e9, dmin = 1e9;
    for (const v of vias) { hmin = Math.min(hmin, v.getState_HoleDiameter()); dmin = Math.min(dmin, v.getState_Diameter()); }
    log.viaMinHole = hmin; log.viaMinDia = dmin;
  }
} catch (e) { log.geomErr = String(e && e.message || e); }
try {
  await eda.sys_FileSystem.saveFileToFileSystem('C:/Users/1/Desktop/ai测试/hardware/pcb/_logs/drc_post.json', new Blob([JSON.stringify({ passed, drc, lines: log.lineCount, vias: log.viaCount, widths: log.widths }, null, 1)], { type: 'application/json' }), undefined);
} catch (e) { log.saveErr = String(e && e.message || e); }
return log;
