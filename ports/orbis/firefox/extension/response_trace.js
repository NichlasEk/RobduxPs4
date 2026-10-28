// Observe only failed verifier API responses. Forward every byte unchanged.
// No body, URL query, token, free-form error message or header value is exported.
function installResponseTrace(fixtureMode) {
  const urls = ['https://apis.roblox.com/*'];
  if (fixtureMode) urls.push('http://127.0.0.1/*');
  browser.webRequest.onHeadersReceived.addListener(details => {
    if (!active || details.tabId !== active.tab || ![401,403].includes(details.statusCode)) return;
    const url = new URL(details.url);
    const local = fixtureMode && url.origin === 'http://127.0.0.1:18764' && url.pathname === '/captcha/fixture';
    const route = requestRoute(url);
    if (!local && !(permitted(details.url) && url.hostname === 'apis.roblox.com' && ['captcha','challenge','rotating_client_prelude'].includes(route))) return;
    const owner = active.id;
    let filter;
    try {filter = browser.webRequest.filterResponseData(details.requestId);} catch (_) {return;}
    let chunks = [], size = 0, finished = false;
    const report = (result, codes=[], messages=[]) => {
      if (finished) return;
      finished = true; clearTimeout(timer); chunks = [];
      if (active?.id === owner) send({type:'response_error',id:owner,origin:url.origin,route,status:details.statusCode,result,codes,messages});
    };
    const timer = setTimeout(() => {try {filter.disconnect();} catch (_) {} report('timeout');},10000);
    filter.ondata = event => {
      filter.write(event.data);
      size += event.data.byteLength;
      if (size > 65536) {filter.disconnect();report('too_large');return;}
      chunks.push(new Uint8Array(event.data));
    };
    filter.onstop = () => {
      filter.close();
      if (finished) return;
      try {
        const bytes = new Uint8Array(size);let offset=0;
        for(const chunk of chunks){bytes.set(chunk,offset);offset+=chunk.byteLength;}
        const body = JSON.parse(new TextDecoder().decode(bytes));
        const errors = Array.isArray(body?.errors) ? body.errors.slice(0,16) : [];
        const codes = errors.map(e=>e?.code).filter(c=>Number.isSafeInteger(c));
        const known = new Map([
          ['Token Validation Failed','csrf_validation_failed'],
          ['Authentication token is missing','authentication_token_missing'],
          ['Challenge is required to authorize the request','challenge_required']
        ]);
        const messages = errors.map(e=>known.get(e?.message)).filter(Boolean);
        report(Array.isArray(body?.errors)?'json_errors':'json_other',codes,messages);
      } catch (_) {report('not_json');}
    };
    filter.onerror = () => {try {filter.disconnect();} catch (_) {} report('stream_error');};
    return {};
  }, {urls,types:['xmlhttprequest']}, ['blocking']);
}
