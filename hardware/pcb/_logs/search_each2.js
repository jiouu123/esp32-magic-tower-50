const queries = ['0805W8F330JT5E', 'CL21B104KBCNNNC', 'CL21A106KOQNNNE', '1x22P 排母', '1x8P 排母', '6*6*5 轻触开关', 'HDR-TH_22P-P2.54-V-F', 'HDR-TH_8P-P2.54-V-F'];
const out = [];
for (const q of queries) {
  let items = [];
  try { items = await eda.lib_Device.search(q, undefined, undefined, undefined, 8, 1); } catch (e) { out.push({ q, error: String(e && e.message || e) }); continue; }
  out.push({ q, count: items.length, items: items.slice(0,8).map(d => ({
    name: d.name, uuid: d.uuid, fp: d.footprintName,
    sp: d.otherProperty?.['Supplier Part'], mpn: d.otherProperty?.['Manufacturer Part'],
    mfr: d.otherProperty?.['Manufacturer'], cls: d.otherProperty?.['JLCPCB Part Class'],
    desc: d.description, fpUuid: d.footprintUuid
  })) });
}
return out;
