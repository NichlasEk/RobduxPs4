// Same Android hybrid contract as Cordial's Linux WebView. No payload logging.
(() => {
  const target = window.wrappedJSObject;
  const executeRoblox = value => {
    if (typeof value !== 'string' || value.length > 131072) return;
    let parsed; try {parsed=JSON.parse(value);} catch (_) {return;}
    if (!parsed || Array.isArray(parsed) || typeof parsed !== 'object') return;
    // Same narrow host acknowledgement as cordial-shell/webview_captcha.rs.
    // This acknowledges a page-reported lifecycle event, never solves a challenge
    // or creates a success message. Unknown commands are forwarded unchanged.
    browser.runtime.sendMessage({type:'bridge',payload:value}).then(reply => {
      if (!reply || reply.forwarded !== true ||
          parsed.moduleID !== 'Navigation' || parsed.functionName !== 'navigateToFeature') return;
      const feature = parsed.params?.params?.feature;
      if (feature !== 'CaptchaShown' && feature !== 'CaptchaSuccess') return;
      const id = parsed.callbackID;
      if (typeof id !== 'string' || !id || new TextEncoder().encode(id).length > 1024 || /[\x00-\x1f\x7f]/.test(id)) return;
      const bridge = target.Roblox?.Hybrid?.Bridge;
      if (typeof bridge?.nativeCallback !== 'function') return;
      // Pass data across Firefox's compartment boundary, never evaluate page text.
      bridge.nativeCallback(id, true, cloneInto({}, target));
      // Keep the tab until the engine closes it; an acknowledgement is not login.
    }).catch(() => {});
  };
  Object.defineProperty(target, '__globalRobloxAndroidBridge__', {
    value:cloneInto({executeRoblox},target,{cloneFunctions:true}), configurable:false,writable:false
  });
  Object.defineProperty(target.navigator, 'userAgent', {
    get:exportFunction(() => CORDIAL_WEB_UA,target),configurable:false
  });
})();
