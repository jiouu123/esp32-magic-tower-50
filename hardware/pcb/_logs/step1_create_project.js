const uuid = await eda.dmt_Project.createProject(
  '魔塔50层掌机V2',
  'magic-tower-handheld-v2',
  undefined,
  undefined,
  '魔塔50层掌机主板 V2.0，ESP32-S3-N16R8 + ST7789 2.4寸屏',
  undefined,
  EDMT_ProjectFileFormat.EPRJ3
);
if (!uuid) throw new Error('createProject returned ' + uuid);
await eda.dmt_Project.openProject(uuid);
await eda.dmt_Project.waitForReady();

const schUuid = await eda.dmt_Schematic.createSchematic();
if (!schUuid) throw new Error('createSchematic failed');
const pcbUuid = await eda.dmt_Pcb.createPcb();
if (!pcbUuid) throw new Error('createPcb failed');
const boardName = await eda.dmt_Board.createBoard(schUuid, pcbUuid);
if (!boardName) throw new Error('createBoard failed');
await eda.dmt_Project.waitForReady();
const info = await eda.dmt_Project.getCurrentProjectInfo();
const schInfo = await eda.dmt_Schematic.getSchematicInfo(schUuid);
const pcbInfo = await eda.dmt_Pcb.getPcbInfo(pcbUuid);
return { uuid, boardName, schUuid, pcbUuid, info, schInfo, pcbInfo };
