const log = {};
const p0 = await eda.dmt_Project.getCurrentProjectInfo();
log.before = (p0.data || []).map(b => ({ itemType: b.itemType, name: b.name, sch: b.schematic && b.schematic.name, schUuid: b.schematic && b.schematic.uuid, pcb: b.pcb && b.pcb.name, pcbUuid: b.pcb && b.pcb.uuid }));

const schUuid = '87d26aa19506bc4a';
const pcbUuid = '07aebe7c56fbcce6';
const pageUuid = 'a7c4cab925a24fee';

const schTab = await eda.dmt_EditorControl.openDocument(pageUuid);
if (!schTab || !(await eda.dmt_EditorControl.waitForDocumentReady(schTab))) throw new Error('sch page not ready');
log.schActivated = await eda.dmt_EditorControl.activateDocument(schTab);

const pcbTab = await eda.dmt_EditorControl.openDocument(pcbUuid);
if (!pcbTab || !(await eda.dmt_EditorControl.waitForDocumentReady(pcbTab))) throw new Error('pcb not ready');
log.pcbActivated = await eda.dmt_EditorControl.activateDocument(pcbTab);

log.renamedPcb = await eda.dmt_Pcb.modifyPcbName(pcbUuid, 'Motherboard');
await eda.dmt_Project.waitForReady();
log.pcbInfo = await eda.dmt_Pcb.getPcbInfo(pcbUuid);

log.panelDeleted = await eda.dmt_Panel.deletePanel('be0348dad733c2b9');
log.board1Deleted = await eda.dmt_Board.deleteBoard('Board1');
await eda.dmt_Project.waitForReady();

log.boardRenamed = await eda.dmt_Board.modifyBoardName('Board1_1', 'Motherboard');
await eda.dmt_Project.waitForReady();

log.schActivated2 = await eda.dmt_EditorControl.activateDocument(schTab);
log.renamedSch = await eda.dmt_Schematic.modifySchematicName(schUuid, 'Motherboard');
await eda.dmt_Project.waitForReady();
const si = await eda.dmt_Schematic.getSchematicInfo(schUuid);
log.pageRenameTarget = si.page[0].uuid;
log.renamedPage = await eda.dmt_Schematic.modifySchematicPageName(si.page[0].uuid, 'Main');
await eda.dmt_Project.waitForReady();

const p1 = await eda.dmt_Project.getCurrentProjectInfo();
log.after = (p1.data || []).map(b => ({ itemType: b.itemType, name: b.name, sch: b.schematic && b.schematic.name, schUuid: b.schematic && b.schematic.uuid, pages: b.schematic && b.schematic.page && b.schematic.page.map(x => x.name), pcb: b.pcb && b.pcb.name, pcbUuid: b.pcb && b.pcb.uuid }));
return log;
