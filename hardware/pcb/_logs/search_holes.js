const queries = ['3.2mm 安装孔', 'M3 定位孔', 'mounting hole 3.2', 'NPTH 3.2', '孔 3.2mm', '定位孔'];
const out = [];
for (const q of queries) {
  let items = [];
  try { items = await eda.lib_Device.search(q, undefined, undefined, undefined, 6, 1); } catch (e) { out.push({ q, error: String(e && e.message || e) }); continue; }
  out.push({ q, count: items.length, items: items.slice(0,6).map(d => ({ name: d.name, uuid: d.uuid, fp: d.footprintName, sp: d.otherProperty?.['Supplier Part'], desc: d.description, fpUuid: d.footprintUuid })) });
}
return out;
