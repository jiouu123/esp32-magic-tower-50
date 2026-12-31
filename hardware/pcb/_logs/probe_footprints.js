const sysLib = '0819f05c4eef4c71ace90d822a990e87';
const fps = {
  hdr22: 'de6487b8ce214c47ba653e2a55349b60',
  hdr8: 'b7c4b7552e0b4a3ea0ce0b3ecdec9181',
  r0805: '6cfdf2d0c1ca4752bd1a0125f55b71e9',
  c0805: 'ccb32feceadc4298b406326a506ce8e7',
  sw: '5b2d5450f29e4189954b8825fd23edb7'
};
const out = {};
for (const k of Object.keys(fps)) {
  try {
    const g = await eda.lib_Footprint.getGeometry(fps[k], sysLib);
    out[k] = g;
  } catch (e) { out[k] = { error: String(e && e.message || e) }; }
}
return out;
