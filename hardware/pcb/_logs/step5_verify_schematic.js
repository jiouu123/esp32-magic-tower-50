const p = await eda.dmt_Project.getCurrentProjectInfo();
const log = {};
log.save = await eda.sch_Document.save();
const cons = await eda.sch_Document.waitForAllDocsConsistent({ timeoutMs: 30000 });
log.cons = { ok: cons && cons.ok, timeout: cons && cons.timeout };
const comps = await eda.sch_PrimitiveComponent.getAll();
log.compCount = (comps || []).length;
log.designators = (comps || []).map(c => c.getState_Designator()).sort();
log.wireCount = (await eda.sch_PrimitiveWire.getAll() || []).length;
const drc = await eda.sch_Drc.check(true, false, true);
log.drcIsArray = Array.isArray(drc);
log.drcCount = Array.isArray(drc) ? drc.length : null;
log.drcRaw = Array.isArray(drc) ? drc : drc;
log.drcPassed = await eda.sch_Drc.check(true, false, false);
let net = '';
try { net = await eda.sch_Netlist.getNetlist('Protel2'); } catch (e) { log.netErr = String(e && e.message || e); }
log.netLen = net ? net.length : 0;
if (net) {
  try {
    const saved = await eda.sys_FileSystem.saveFileToFileSystem('C:/Users/1/Desktop/ai测试/hardware/pcb/_logs/schematic_netlist.net', new Blob([net], { type: 'text/plain' }), undefined);
    log.netSaved = saved;
  } catch (e) { log.netSaveErr = String(e && e.message || e); }
  const nets = {};
  for (const m of net.matchAll(/\(\r?\n([^\r\n]+)\r?\n([\s\S]*?)\r?\n\)/g)) {
    const name = m[1].trim();
    const pins = [...m[2].matchAll(/^([A-Za-z0-9_]+)-(\d+)/gm)].map(x => x[1] + '.' + x[2]);
    nets[name] = pins;
  }
  log.nets = nets;
}
return log;
