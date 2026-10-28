// Same Android hybrid contract as Cordial's Linux WebView. No payload logging.
(() => {
  const target = window.wrappedJSObject;
  const executeRoblox = value => {
    if (typeof value !== 'string' || value.length > 131072) return;
    let parsed; try {parsed=JSON.parse(value);} catch (_) {return;}
    if (!parsed || Array.isArray(parsed) || typeof parsed !== 'object') return;
    browser.runtime.sendMessage({type:'bridge',payload:value}).catch(() => {});
  };
  Object.defineProperty(target, '__globalRobloxAndroidBridge__', {
    value:cloneInto({executeRoblox},target,{cloneFunctions:true}), configurable:false,writable:false
  });
  Object.defineProperty(target.navigator, 'userAgent', {
    get:exportFunction(() => CORDIAL_WEB_UA,target),configurable:false
  });
})();
