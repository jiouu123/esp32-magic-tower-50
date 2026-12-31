const queries = [
  '33Ω 0805 ±1%',
  '100nF 0805 50V X7R',
  '10uF 0805 16V',
  '1x22P 2.54mm 排母',
  '1x8P 2.54mm 排母',
  '6x6x5 轻触开关 直插 4脚'
];
const groups = await eda.lib_Device.batchSearchDevices({ queries: queries.map(wd => ({ wd, limit: 6 })) });
return groups.map(g => ({ wd: g.wd, total: g.total, devices: (g.devices||[]).map(d => ({
  name: d.name, uuid: d.uuid, sym: d.symbol && d.symbol.name, fp: d.footprint && d.footprint.name,
  supplier: d.supplierId, mpn: d.manufacturerPart, mfr: d.manufacturer,
  desc: d.description, pkg: d.package, class: d.jlcpcbPartClass || d.otherProperty?.['JLCPCB Part Class']
})) }));
