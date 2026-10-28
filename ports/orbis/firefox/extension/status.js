setInterval(async () => {document.getElementById('status').textContent=await browser.runtime.sendMessage({type:'status'});},500);
