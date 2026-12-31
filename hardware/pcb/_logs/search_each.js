const queries = ['33Ω 0805 1%', '100nF 0805 50V X7R', '10uF 0805 16V', '1x22P 2.54 排母', '1x8P 2.54 排母', '6x6x5 轻触开关 直插'];
const out = [];
for (const q of queries) {
  let items = [];
  try { items = await eda.lib_Device.search(q, undefined, undefined, undefined, 6, 1); } catch (e) { out.push({ q, error: String(e && e.message || e) }); continue; }
  out.push({ q, count: items.length, items: items.slice(0,6).map(d => ({
    name: d.name, uuid: d.uuid, sym: d.symbolName, fp: d.footprintName,
    sp: d.otherProperty?.['Supplier Part'], mpn: d.otherProperty?.['Manufacturer Part'],
    mfr: d.otherProperty?.['Manufacturer'], cls: d.otherProperty?.['JLCPCB Part Class'],
    desc: d.description, fpUuid: d.footprintUuid, symUuid: d.symbolUuid
  })) });
}
return out;
