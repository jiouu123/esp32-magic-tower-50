const F = 39.37007874015748;
const BH = 92;
const X = (mm) => mm * F;
const Y = (mm) => (BH - mm) * F;
// align: 3 LEFT_BOTTOM, 4 CENTER_TOP, 6 CENTER_BOTTOM
const labels = [
  // board name / info (top-left strip)
  ['MAGIC TOWER 50F V2.0', 7.2, 3.7, 46, 3, 0],
  ['ESP32-S3 + ST7789 2.4in', 7.2, 5.3, 34, 3, 0],
  // LCD overhang note (top-right strip)
  ['LCD OVERHANG 22.6MM', 70.0, 3.7, 34, 3, 0],
  ['UPSIDE / ROT180', 70.0, 5.3, 34, 3, 0],
  // LCD pin names (above pads, toward overhang side)
  ['BLK', 37.565, 50.85, 34, 6, 0],
  ['CS', 40.105, 50.85, 34, 6, 0],
  ['DC', 42.645, 50.85, 34, 6, 0],
  ['RES', 45.185, 50.85, 34, 6, 0],
  ['SDA', 47.725, 50.85, 34, 6, 0],
  ['SCL', 50.265, 50.85, 34, 6, 0],
  ['3V3', 52.805, 50.85, 34, 6, 0],
  ['GND', 55.345, 50.85, 34, 6, 0],
  // button labels
  ['UP', 14.5, 67.4, 40, 6, 0],
  ['DOWN', 14.5, 90.6, 40, 6, 0],
  ['LEFT', 6.0, 84.7, 40, 6, 0],
  ['RIGHT', 23.0, 84.7, 40, 6, 0],
  ['A', 79.0, 9.4, 46, 6, 0],
  ['B', 79.0, 23.4, 46, 6, 0],
  ['MENU', 79.0, 37.4, 40, 6, 0],
  // bottom strip info
  ['ESP32-S3-N16R8  USB-C>', 38.0, 90.4, 40, 3, 0]
];
const out = [];
for (const [text, xm, ym, size, align, rot] of labels) {
  try {
    const s = await eda.pcb_PrimitiveString.create(3, X(xm), Y(ym), text, 'default', size, 6, align, rot, false, 0, false, false);
    out.push({ text, id: s && s.getState_PrimitiveId ? s.getState_PrimitiveId() : String(s) });
  } catch (e) {
    out.push({ text, error: String(e && e.message || e) });
  }
}
const saved = await eda.pcb_Document.save();
return { saved, count: out.length, fail: out.filter(o => o.error), out };
