const p = await eda.dmt_Project.getCurrentProjectInfo();
const ctx = { projectId: p.uuid, schematicName: 'Schematic1', pageName: 'P1' };
const LIB = '0819f05c4eef4c71ace90d822a990e87';
const DEV = {
  HDR22: 'YXY-PM2.54-1X22PIN-DIP-H8.5Y',
  HDR8: 'KH-A2541HWV-8P',
  R33: '0805W8F330JT5E',
  R10K: '0805W8F1002T5E_C17414',
  C100N: 'CL21B104KBCNNNC',
  C10U: 'CL21A106KOQNNNE',
  SW: '6*6*5 直插环保260G 耐温复银'
};
const items = [
  ['U1T', 'HDR22', 140, 420, 0],
  ['U1B', 'HDR22', 360, 420, 0],
  ['LCD1', 'HDR8', 640, 700, 0],
  ['R1', 'R33', 520, 640, 0],
  ['R2', 'R33', 700, 640, 0],
  ['R3', 'R10K', 880, 640, 0],
  ['R4', 'R10K', 1060, 640, 0],
  ['R5', 'R10K', 520, 590, 0],
  ['C1', 'C10U', 700, 590, 0],
  ['C2', 'C100N', 880, 590, 0],
  ['C3', 'C10U', 1060, 590, 0],
  ['C4', 'C100N', 520, 540, 0],
  ['R6', 'R10K', 520, 450, 0],
  ['C5', 'C100N', 700, 450, 0],
  ['SW1', 'SW', 880, 450, 0],
  ['R7', 'R10K', 520, 395, 0],
  ['C6', 'C100N', 700, 395, 0],
  ['SW2', 'SW', 880, 395, 0],
  ['R8', 'R10K', 520, 340, 0],
  ['C7', 'C100N', 700, 340, 0],
  ['SW3', 'SW', 880, 340, 0],
  ['R9', 'R10K', 520, 285, 0],
  ['C8', 'C100N', 700, 285, 0],
  ['SW4', 'SW', 880, 285, 0],
  ['R10', 'R10K', 520, 230, 0],
  ['C9', 'C100N', 700, 230, 0],
  ['SW5', 'SW', 880, 230, 0],
  ['R11', 'R10K', 520, 175, 0],
  ['C10', 'C100N', 700, 175, 0],
  ['SW6', 'SW', 880, 175, 0],
  ['R12', 'R10K', 520, 120, 0],
  ['C11', 'C100N', 700, 120, 0],
  ['SW7', 'SW', 880, 120, 0]
];
const placed = [];
for (const [ref, type, x, y, rot] of items) {
  const r = await eda.sch_SourcePrimitiveComponent.add({ ...ctx, libraryUuid: LIB, name: DEV[type], x, y, designator: ref, rotation: rot, mirror: false });
  if (!r.ok) { return { error: ref + ': ' + JSON.stringify(r.error), placed }; }
  placed.push({ ref, type, id: r.value.primitiveId, x, y, rot });
}
return { count: placed.length, placed };
