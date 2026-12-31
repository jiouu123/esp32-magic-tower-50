const queries = ['22P 单排 排母 2.54 直插', 'PZ254V-11-22P', 'HDR-TH_22P-P2.54-V-F', '2.54 1x22P', '6*6*5 直插 4脚', 'TS-1102S', '轻触开关 6*6*5 立式 直插'];
const out = [];
for (const q of queries) {
  let items = [];
  try { items = await eda.lib_Device.search(q, undefined, undefined, undefined, 8, 1); } catch (e) { out.push({ q, error: String(e && e.message || e) }); continue; }
  out.push({ q, count: items.length, items: items.slice(0,8).map(d => ({
    name: d.name, uuid: d.uuid, fp: d.footprintName,
    sp: d.otherProperty?.['Supplier Part'], mpn: d.otherProperty?.['Manufacturer Part'],
    cls: d.otherProperty?.['JLCPCB Part Class'], desc: d.description, fpUuid: d.footprintUuid
  })) });
}
return out;
