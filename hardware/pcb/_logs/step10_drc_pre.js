const log = {};
try { log.ruleName = await eda.pcb_Drc.getCurrentRuleConfigurationName(); } catch (e) { log.ruleErr = String(e && e.message || e); }
let cfg = null;
try { cfg = await eda.pcb_Drc.getCurrentRuleConfiguration(); } catch (e) { log.cfgErr = String(e && e.message || e); }
try { const all = await eda.pcb_Drc.getAllRuleConfigurations(); log.allRuleNames = (all || []).map(x => x && (x.name || x.configName || Object.keys(x).slice(0,3).join('/'))); } catch (e) { log.allErr = String(e && e.message || e); }
let drc = null;
try { drc = await eda.pcb_Drc.checkDetailed({ includeGroups: true }); } catch (e) { log.drcErr = String(e && e.message || e); }
const summary = drc ? { state: drc.state, totalCount: drc.totalCount, failedItems: drc.failedItems, groups: drc.groups, violationCount: (drc.violations || []).length } : null;
try {
  await eda.sys_FileSystem.saveFileToFileSystem('C:/Users/1/Desktop/ai测试/hardware/pcb/_logs/drc_pre.json', new Blob([JSON.stringify({ ruleName: log.ruleName, cfg, drc }, null, 1)], { type: 'application/json' }), undefined);
} catch (e) { log.saveErr = String(e && e.message || e); }
const sample = drc && drc.violations ? drc.violations.slice(0, 12) : [];
return { ruleName: log.ruleName, cfgKeys: cfg ? Object.keys(cfg).slice(0, 30) : null, cfg: cfg ? JSON.stringify(cfg).slice(0, 1800) : null, summary, sample };
