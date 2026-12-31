const p = await eda.dmt_Project.getCurrentProjectInfo();
const ctx = { projectId: p.uuid, schematicName: 'Schematic1', pageName: 'P1' };
const sysLib = '0819f05c4eef4c71ace90d822a990e87';
const defs = [
  ['U1T', 'YXY-PM2.54-1X22PIN-DIP-H8.5Y', 150, 420, 0],
  ['R1', '0805W8F330JT5E', 400, 600, 0],
  ['SW1', '6*6*5 直插环保260G 耐温复银', 600, 500, 0]
];
const out = [];
for (const [ref, name, x, y, rot] of defs) {
  const r = await eda.sch_SourcePrimitiveComponent.add({ ...ctx, libraryUuid: sysLib, name, x, y, designator: ref, rotation: rot, mirror: false });
  if (!r.ok) { out.push({ ref, addError: r.error }); continue; }
  const id = r.value.primitiveId;
  const g = await eda.sch_SourcePin.getGeometry({ ...ctx, primitiveId: id });
  const c = await eda.sch_SourcePrimitiveComponent.get({ ...ctx, primitiveId: id });
  out.push({ ref, name, id, addValue: r.value, comp: c.ok ? c.value : c.error, pins: g.ok ? g.value : g.error });
}
return out;
