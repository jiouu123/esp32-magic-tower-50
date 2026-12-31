const __CLI_OVERRIDE__ = { args: {"tag":"lcd_passives","refs":["LCD1","R1","R2","R3","R4","R5","R6","R7","R8","R9","R10","R11","R12","C1","C2","C3","C4"]} };
const args = __CLI_OVERRIDE__.args || {};
const refs = args.refs || [];
const tag = args.tag || 'batch';
const p = await eda.dmt_Project.getCurrentProjectInfo();
const ctx = { projectId: p.uuid, schematicName: 'Schematic1', pageName: 'P1' };

const BTN = { SW1: 'BTN_UP', SW2: 'BTN_DOWN', SW3: 'BTN_LEFT', SW4: 'BTN_RIGHT', SW5: 'BTN_A', SW6: 'BTN_B', SW7: 'BTN_MENU' };
const spec = {
  U1T: { 1: 'GND', 2: 'GND', 3: null, 4: null, 5: 'BTN_MENU', 6: null, 7: null, 8: null, 9: null, 10: null, 11: null, 12: null, 13: null, 14: null, 15: null, 16: null, 17: null, 18: 'BTN_B', 19: 'BTN_A', 20: null, 21: null, 22: 'GND' },
  U1B: { 1: 'GND', 2: null, 3: 'LCD_RES', 4: 'LCD_BLK', 5: 'GPIO12', 6: 'GPIO11', 7: 'LCD_CS', 8: 'LCD_DC', 9: null, 10: null, 11: null, 12: null, 13: null, 14: null, 15: null, 16: 'BTN_RIGHT', 17: 'BTN_LEFT', 18: 'BTN_DOWN', 19: 'BTN_UP', 20: null, 21: '3V3', 22: '3V3' },
  LCD1: { 1: 'LCD_BLK', 2: 'LCD_CS', 3: 'LCD_DC', 4: 'LCD_RES', 5: 'LCD_SDA', 6: 'LCD_SCL', 7: '3V3', 8: 'GND' },
  R1: { 1: 'GPIO12', 2: 'LCD_SCL' },
  R2: { 1: 'GPIO11', 2: 'LCD_SDA' },
  R3: { 1: '3V3', 2: 'LCD_RES' },
  R4: { 1: '3V3', 2: 'LCD_CS' },
  R5: { 1: 'LCD_BLK', 2: 'GND' },
  R6: { 1: '3V3', 2: 'BTN_UP' },
  R7: { 1: '3V3', 2: 'BTN_DOWN' },
  R8: { 1: '3V3', 2: 'BTN_LEFT' },
  R9: { 1: '3V3', 2: 'BTN_RIGHT' },
  R10: { 1: '3V3', 2: 'BTN_A' },
  R11: { 1: '3V3', 2: 'BTN_B' },
  R12: { 1: '3V3', 2: 'BTN_MENU' },
  C1: { 1: '3V3', 2: 'GND' }, C2: { 1: '3V3', 2: 'GND' }, C3: { 1: '3V3', 2: 'GND' }, C4: { 1: '3V3', 2: 'GND' },
  C5: { 1: 'BTN_UP', 2: 'GND' }, C6: { 1: 'BTN_DOWN', 2: 'GND' }, C7: { 1: 'BTN_LEFT', 2: 'GND' }, C8: { 1: 'BTN_RIGHT', 2: 'GND' },
  C9: { 1: 'BTN_A', 2: 'GND' }, C10: { 1: 'BTN_B', 2: 'GND' }, C11: { 1: 'BTN_MENU', 2: 'GND' }
};
for (const sw of Object.keys(BTN)) spec[sw] = { 1: BTN[sw], 2: 'GND', 3: BTN[sw], 4: 'GND' };

const comps = await eda.sch_PrimitiveComponent.getAll();
const byRef = {};
for (const c of comps) byRef[c.getState_Designator()] = c.getState_PrimitiveId();
const detail = [];
const fail = [];
let wires = 0, labels = 0, ncs = 0;
for (const ref of refs) {
  const id = byRef[ref];
  if (!id) { fail.push(ref + ': component not found'); continue; }
  const g = await eda.sch_SourcePin.getGeometry({ ...ctx, primitiveId: id });
  if (!g.ok) { fail.push(ref + ': geometry ' + JSON.stringify(g.error)); continue; }
  for (const pin of g.value) {
    const num = String(pin.pinNumber);
    const net = spec[ref] ? spec[ref][num] : undefined;
    if (net === undefined) { fail.push(ref + '.' + num + ': no spec'); continue; }
    if (net === null) {
      const r = await eda.sch_SourcePin.setNoConnect({ ...ctx, primitiveId: id, pinId: pin.pinId, noConnect: true });
      if (r && r.ok) ncs++; else fail.push(ref + '.' + num + ' NC: ' + JSON.stringify(r && r.error));
      detail.push({ ref, pin: num, id: pin.pinId, x: pin.x, y: pin.y, side: pin.side, net: 'NC' });
      continue;
    }
    const side = String(pin.side || '').toLowerCase();
    let dx = 0, dy = 0;
    if (side.includes('left')) dx = -30;
    else if (side.includes('right')) dx = 30;
    else if (side.includes('top')) dy = 30;
    else if (side.includes('bottom')) dy = -30;
    else { dx = pin.x < 1000 ? -30 : 30; }
    const ex = pin.x + dx, ey = pin.y + dy;
    const w = await eda.sch_SourcePrimitiveWire.add({ ...ctx, line: [pin.x, pin.y, ex, ey] });
    if (!w.ok) { fail.push(ref + '.' + num + ' wire: ' + JSON.stringify(w.error)); continue; }
    wires++;
    const l = await eda.sch_SourcePrimitiveAttribute.addNetLabel({ ...ctx, net, x: ex, y: ey, rotation: 0, mirror: false });
    if (!l.ok) { fail.push(ref + '.' + num + ' label: ' + JSON.stringify(l.error)); continue; }
    labels++;
    detail.push({ ref, pin: num, id: pin.pinId, x: pin.x, y: pin.y, side: pin.side, net, wireId: w.value && (w.value.primitiveId || w.value.wireGroupId || w.value), labelId: l.value && (l.value.primitiveId || l.value) });
  }
}
const path = 'C:/Users/1/Desktop/ai测试/hardware/pcb/_logs/wire_' + tag + '.json';
try {
  await eda.sys_FileSystem.saveFileToFileSystem(path, new Blob([JSON.stringify({ tag, refs, wires, labels, ncs, fail, detail }, null, 1)], { type: 'application/json' }), undefined);
} catch (e) { fail.push('saveLog: ' + String(e && e.message || e)); }
return { tag, comps: refs.length, wires, labels, ncs, fail };

