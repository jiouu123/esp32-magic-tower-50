const p = await eda.dmt_Project.getCurrentProjectInfo();
const info = p.data.find(b => b.itemType === 'Board');
const schPageUuid = info.schematic.page[0].uuid;
const pcbUuid = info.pcb.uuid;
const log = {};

// 1) schematic png (full page) via ManufactureData
const schTab = await eda.dmt_EditorControl.openDocument(schPageUuid);
if (!schTab || !(await eda.dmt_EditorControl.waitForDocumentReady(schTab))) throw new Error('sch not ready');
log.schAct = await eda.dmt_EditorControl.activateDocument(schTab);
await eda.sch_Document.save();
await eda.sch_Document.waitForAllDocsConsistent({ timeoutMs: 30000 });
try {
  const png = await eda.sch_ManufactureData.getPngFile('schematic', { width: 1800 });
  log.schPng = png ? { name: png.name, size: png.size } : null;
  if (png) {
    log.schPngSaved = await eda.sys_FileSystem.saveFileToFileSystem('C:/Users/1/Desktop/ai测试/hardware/pcb/schematic.png', png, undefined);
  }
} catch (e) { log.schPngErr = String(e && e.message || e); }

// 2) pcb preview
const pcbTab = await eda.dmt_EditorControl.openDocument(pcbUuid);
if (!pcbTab || !(await eda.dmt_EditorControl.waitForDocumentReady(pcbTab))) throw new Error('pcb not ready');
log.pcbAct = await eda.dmt_EditorControl.activateDocument(pcbTab);
log.zoom = await eda.pcb_Document.zoomToBoardOutline();
await new Promise(r => eda.sys_Timer.setTimeoutTimer('shot-delay', 800, r));
try {
  const img = await eda.dmt_EditorControl.getCurrentRenderedAreaImage(pcbTab);
  log.pcbImg = img ? { size: img.size, type: img.type } : null;
  if (img) {
    log.pcbImgSaved = await eda.sys_FileSystem.saveFileToFileSystem('C:/Users/1/Desktop/ai测试/hardware/pcb/preview_pcb.png', img, undefined);
    log.pcbImgSaved2 = await eda.sys_FileSystem.saveFileToFileSystem('C:/Users/1/Desktop/ai测试/hardware/pcb/preview_top.png', img, undefined);
  }
} catch (e) { log.pcbImgErr = String(e && e.message || e); }
return log;
