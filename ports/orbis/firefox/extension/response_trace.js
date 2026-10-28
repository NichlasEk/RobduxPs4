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
    const report = (result, codes=[], messages=[], shape={}) => {
      if (finished) return;
      finished = true; clearTimeout(timer); chunks = [];
      if (active?.id === owner) send({type:'response_error',id:owner,origin:url.origin,route,status:details.statusCode,result,codes,messages,shape});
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
        const objects = [...errors, body, body?.error];
        const codes = [...new Set(objects.flatMap(e=>[e?.code,e?.errorCode]).filter(c=>Number.isSafeInteger(c)))].slice(0,16);
        // Known field names and types only. Never preserve their string values.
        const shape = {};
        const type = value => value===null?'null':Array.isArray(value)?'array':typeof value;
        shape.root = type(body);
        if (body && typeof body==='object' && !Array.isArray(body)) {
          for (const key of ['errors','error','code','errorCode','errorMessage','message','success','challengeId','challengeType','challengeMetadata']) {
            if (Object.hasOwn(body,key)) shape[key]=type(body[key]);
          }
        }
        const known = new Map([
          ['Token Validation Failed','csrf_validation_failed'],
          ['Authentication token is missing','authentication_token_missing'],
          ['Challenge is required to authorize the request','challenge_required']
        ]);
        const messages = [...new Set(objects.flatMap(e=>[known.get(e?.message),known.get(e?.errorMessage)]).filter(Boolean))];
        report(Array.isArray(body?.errors)?'json_errors':'json_other',codes,messages,shape);
      } catch (_) {report('not_json');}
    };
    filter.onerror = () => {try {filter.disconnect();} catch (_) {} report('stream_error');};
    return {};
  }, {urls,types:['xmlhttprequest']}, ['blocking']);
}
