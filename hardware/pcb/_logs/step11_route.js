const log = {};
const pcbUuid = '07aebe7c56fbcce6';
const tabId = await eda.dmt_EditorControl.openDocument(pcbUuid);
if (!tabId || !(await eda.dmt_EditorControl.waitForDocumentReady(tabId))) throw new Error('PCB 未就绪');
log.activated = await eda.dmt_EditorControl.activateDocument(tabId);
log.tabId = tabId;
let start;
try {
  start = await eda.pcb_Document.startAutoRouting({ optimization: 2 });
} catch (e) {
  return { activated: log.activated, startError: String(e && e.message || e), details: e && e.details };
}
if (!start || !start.jobId) return { start };
const jobId = start.jobId;
let status = null;
const states = [];
for (let i = 0; i < 240; i++) {
  status = await eda.pcb_Document.getAutoJobStatus(jobId);
  if (!status) break;
  if (i % 5 === 0) states.push({ i, state: status.state, progress: status.progress, partial: status.partial });
  if (status.state === 'completed' || status.state === 'failed' || status.state === 'canceled') break;
  await new Promise((resolve, reject) => {
    if (!eda.sys_Timer.setTimeoutTimer('poll-' + jobId + '-' + i, 1000, resolve)) reject(new Error('timer failed'));
  });
}
log.status = status;
try { log.jobLog = await eda.pcb_Document.getAutoJobLog(jobId); } catch (e) { log.logErr = String(e && e.message || e); }
log.states = states;
log.saved = await eda.pcb_Document.save();
return log;
