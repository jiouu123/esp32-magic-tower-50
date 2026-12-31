const p = await eda.dmt_Project.getCurrentProjectInfo();
const log = {};
const pcbUuid = '07aebe7c56fbcce6';
const tabId = await eda.dmt_EditorControl.openDocument(pcbUuid);
if (!tabId || !(await eda.dmt_EditorControl.waitForDocumentReady(tabId))) throw new Error('PCB 未就绪');
log.tabId = tabId;
log.activated = await eda.dmt_EditorControl.activateDocument(tabId);

const F = 39.37007874015748;
const W = 90 * F, H = 92 * F;
const poly = eda.pcb_MathPolygon.createPolygon([0, 0, 'L', W, 0, W, H, 0, H, 0, 0]);
const outline = await eda.pcb_PrimitivePolyline.create('', 11, poly, 10, false);
log.outlineId = outline && outline.getState_PrimitiveId ? outline.getState_PrimitiveId() : String(outline);

const imported = await eda.pcb_Document.importChanges(undefined, true);
log.imported = imported;
log.saved1 = await eda.pcb_Document.save();

const comps = await eda.pcb_PrimitiveComponent.getAll();
log.count = (comps || []).length;
log.comps = (comps || []).map(c => ({ des: c.getState_Designator(), id: c.getState_PrimitiveId(), x: c.getState_X(), y: c.getState_Y(), rot: c.getState_Rotation(), layer: c.getState_Layer(), fp: c.getState_FootprintName ? c.getState_FootprintName() : undefined }));
try { log.nets = await eda.pcb_Net.getAllNetsName(); } catch (e) { log.netErr = String(e && e.message || e); }
return log;
