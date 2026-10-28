/* Only this extension's controlled tab may reach the native bridge. */
let port, active = null, registration = null, fixture = false;
let status = 'Ansluter till shad…';
function permitted(url) {
  try { const u = new URL(url); return u.protocol === 'https:' && !u.username && !u.password &&
    (!u.port || u.port === '443') && (u.hostname === 'roblox.com' || u.hostname.endsWith('.roblox.com')); }
  catch (_) { return false; }
}
function allowed(url) { return permitted(url) || (fixture && url === 'http://127.0.0.1:18764/fixture.html'); }
function send(message) { if (port) port.postMessage(message); }
async function closeWindow(id) {
  if (!active || active.id !== id) return;
  const tab = active.tab; active = null;
  await browser.tabs.remove(tab).catch(() => {});
}
async function openWindow(event) {
  if (!allowed(event.url)) throw new Error('origin');
  // Keep Firefox's real browser identity; add only the Android app bridge tokens.
  const ua = navigator.userAgent + ' ' + event.ua;
  if (active) await closeWindow(active.id);
  if (registration) await registration.unregister();
  registration = await browser.contentScripts.register({
    matches: fixture ? ['http://127.0.0.1/*'] : ['https://roblox.com/*', 'https://*.roblox.com/*'],
    runAt: 'document_start', allFrames: false,
    js: [{code: `const CORDIAL_WEB_UA = ${JSON.stringify(ua)};`}, {file: 'content.js'}]
  });
  const tab = await browser.tabs.create({url:'about:blank',active:true});
  active = {id:event.id,tab:tab.id,ua};
  await browser.tabs.update(tab.id, {url:event.url});
  await browser.windows.update(tab.windowId, {focused:true});
  status = 'Verifieringssidan är öppen. Slutför den i Firefox.';
}
browser.webRequest.onBeforeSendHeaders.addListener(details => {
  if (!active || details.tabId !== active.tab || !allowed(details.url)) return {};
  const headers = details.requestHeaders.filter(h => h.name.toLowerCase() !== 'user-agent');
  headers.push({name:'User-Agent',value:active.ua}); return {requestHeaders:headers};
}, {urls:['https://roblox.com/*','https://*.roblox.com/*']}, ['blocking','requestHeaders']);
function networkFailure(details) {
  if (!active || details.tabId !== active.tab || !permitted(details.url)) return;
  send({type:'network',id:active.id,origin:new URL(details.url).origin,status:details.statusCode || 0});
}
browser.webRequest.onCompleted.addListener(details => {if(details.statusCode >= 400) networkFailure(details);}, {urls:['https://roblox.com/*','https://*.roblox.com/*']});
browser.webRequest.onErrorOccurred.addListener(networkFailure, {urls:['https://roblox.com/*','https://*.roblox.com/*']});
browser.runtime.onMessage.addListener((message, sender) => {
  if (message.type === 'status' && sender.url === browser.runtime.getURL('status.html')) return Promise.resolve(status);
  if (!active || !sender.tab || sender.tab.id !== active.tab || sender.frameId !== 0 || !allowed(sender.url)) return;
  if (message.type === 'bridge' && typeof message.payload === 'string' && message.payload.length <= 131072) {
    let value; try {value=JSON.parse(message.payload);} catch (_) {return;}
    if (!value || Array.isArray(value) || typeof value !== 'object') return;
    send({type:'bridge',id:active.id,url:sender.url,payload:message.payload});
    status = 'Svar skickat till Roblox. Väntar på klienten…';
  }
});
browser.tabs.onRemoved.addListener(tab => {
  if (active && active.tab === tab) {
    send({type:'closed',id:active.id}); active=null; status='Verifieringsfönstret stängdes.';
  }
});
let chain = Promise.resolve();
port = browser.runtime.connectNative('org.eutherworks.robdux_web');
port.onMessage.addListener(message => {
  chain = chain.then(async () => {
    if (message.type === 'hello') {
      fixture = message.fixture === true; status='Redo. Logga in i Roblox-fönstret; verifieringen öppnas här.';
      await browser.tabs.create({url:browser.runtime.getURL('status.html')});
    } else if (message.type === 'events') {
      for (const event of message.events) {
        if (event.type === 'open') await openWindow(event);
        else if (event.type === 'close') await closeWindow(event.id);
      }
    } else if (message.type === 'error') status='Bryggan avvisade ett meddelande. Kontrollera den lokala statusloggen.';
  }).catch(() => {status='Kunde inte öppna verifieringen.';send({type:'error'});});
});
port.onDisconnect.addListener(() => {port=null;status='Anslutningen till shad är stängd.';});
send({type:'hello'});
setInterval(() => send({type:'poll'}), 150);
