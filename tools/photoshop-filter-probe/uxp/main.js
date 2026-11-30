const {core, messaging} = require('photoshop');
const {entrypoints, storage} = require('uxp');
const component = '151500pxTextFilterProbe';
const filterName = '151500px Text Filter Probe';
const replyComponent = '151500pxTextFilterReply';
const replyName = '151500px Filter Bridge Reply';
const capable = typeof messaging?.addSDKMessagingListener === 'function' &&
    typeof messaging?.sendSDKPluginMessage === 'function';
let pending = null;
let state = capable ? 'ready' : 'messaging-unavailable';
async function record() {
    const folder = await storage.localFileSystem.getDataFolder();
    const file = await folder.createFile('filter-probe-receipt.json', {overwrite:true});
    await file.write(JSON.stringify({state, challenge:pending, time:Date.now()}));
}
async function receive(event) {
    const {textFilterProbeStage:stage, textFilterProbeChallenge:challenge} = event?.message || {};
    if (!Number.isSafeInteger(challenge) || challenge <= 0) return;
    if (stage === 1 && [component, filterName].includes(event.pluginId)) {
        pending = challenge;
        state = 'native-to-uxp';
        await record();
        try {
            await messaging.sendSDKPluginMessage(replyComponent, {textFilterProbeStage:2, textFilterProbeChallenge:challenge});
        } catch (error) {
            state = 'return-failed';
            await record();
            console.warn(String(error));
        }
    } else if (stage === 3 && [replyComponent, replyName].includes(event.pluginId) &&
        state === 'native-to-uxp' && challenge === pending) {
        state = 'round-trip-confirmed';
        await record();
    }
}
if (capable) messaging.addSDKMessagingListener(event => receive(event).catch(error => console.warn(String(error))));
entrypoints.setup({commands:{status:async () => { await record(); await core.showAlert(state); }}});
record().catch(error => console.warn(String(error)));
