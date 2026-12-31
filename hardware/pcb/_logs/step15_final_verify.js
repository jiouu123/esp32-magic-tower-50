const log = {};
await eda.dmt_Project.waitForReady();
const p = await eda.dmt_Project.getCurrentProjectInfo();
log.project = { uuid: p.uuid, friendlyName: p.friendlyName, description: p.description, boards: (p.data || []).filter(b => b.itemType === 'Board').map(b => ({ name: b.name, sch: b.schematic && b.schematic.name, schUuid: b.schematic && b.schematic.uuid, pages: b.schematic && b.schematic.page.map(x => x.name), pcb: b.pcb && b.pcb.name, pcbUuid: b.pcb && b.pcb.uuid })) };
const board = (p.data || []).find(b => b.itemType === 'Board');
const pcbUuid = board.pcb.uuid;
const schPageUuid = board.schematic.page[0].uuid;

// PCB verification
const pcbTab = await eda.dmt_EditorControl.openDocument(pcbUuid);
log.pcbReady = !!(pcbTab && await eda.dmt_EditorControl.waitForDocumentReady(pcbTab));
log.pcbActivated = await eda.dmt_EditorControl.activateDocument(pcbTab);
const comps = await eda.pcb_PrimitiveComponent.getAll();
const refs = (comps || []).map(c => c.getState_Designator()).sort();
let padCount = 0;
for (const c of comps || []) { padCount += (await eda.pcb_PrimitiveComponent.getAllPinsByPrimitiveId(c.getState_PrimitiveId()) || []).length; }
const lines = await eda.pcb_PrimitiveLine.getAll();
const vias = await eda.pcb_PrimitiveVia.getAll();
const strings = await eda.pcb_PrimitiveString.getAll(3);
let dOpen = await eda.pcb_Drc.checkDetailed({ includeGroups: true });
log.pcb = { compCount: refs.length, refs, padCount, lineCount: (lines || []).length, viaCount: (vias || []).length, silkStringCount: (strings || []).length, nets: await eda.pcb_Net.getAllNetsName(), drcState: dOpen.state, drcTotal: dOpen.totalCount, drcGroups: dOpen.groups };
log.pcbDrcPassed = await eda.pcb_Drc.check(true, false, false);

// Schematic verification
const schTab = await eda.dmt_EditorControl.openDocument(schPageUuid);
log.schReady = !!(schTab && await eda.dmt_EditorControl.waitForDocumentReady(schTab));
log.schActivated = await eda.dmt_EditorControl.activateDocument(schTab);
const scomps = await eda.sch_PrimitiveComponent.getAll();
log.schComps = (scomps || []).length;
log.schDrc = await eda.sch_Drc.check(true, false, true);
log.schDrcPassed = await eda.sch_Drc.check(true, false, false);

await eda.sys_FileSystem.saveFileToFileSystem('C:/Users/1/Desktop/ai测试/hardware/pcb/_logs/final_verify.json', new Blob([JSON.stringify(log, null, 1)], { type: 'application/json' }), undefined);
return log;
