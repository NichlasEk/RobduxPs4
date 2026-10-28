const vm=require('node:vm'),fs=require('node:fs'),assert=require('node:assert/strict');
let listener, nativeListener, sent=[];
const event={addListener(){}};
const port={postMessage:m=>sent.push(m),onMessage:{addListener:fn=>nativeListener=fn},onDisconnect:event};
const browser={runtime:{connectNative:()=>port,onMessage:{addListener:fn=>listener=fn},getURL:p=>'moz-extension://fixture/'+p},tabs:{onRemoved:event},webRequest:{onBeforeSendHeaders:event,onCompleted:event,onErrorOccurred:event}};
const context=vm.createContext({browser,URL,navigator:{userAgent:"Fixture Firefox"},setInterval(){},setTimeout,clearTimeout});
vm.runInContext(fs.readFileSync(__dirname+'/extension/background.js','utf8'),context);
vm.runInContext("active={id:'owned',tab:7,ua:'test'}",context);sent=[];
const good={tab:{id:7},frameId:0,url:'https://www.roblox.com/verifier'};
const payload='{"moduleID":"Fixture"}';
for(const sender of [{...good,tab:{id:8}},{...good,frameId:1},{...good,url:'https://evil.test/'},{...good,url:'https://roblox.com.evil.test/'}])listener({type:'bridge',payload},sender);
for(const bad of ['[]','null','not json','x'.repeat(131073)])listener({type:'bridge',payload:bad},good);
assert.equal(sent.length,0);
const reply=listener({type:'bridge',payload},good);assert.equal(sent.length,1);assert.equal(sent[0].id,'owned');assert.equal(sent[0].payload,payload);
nativeListener({type:'ack',operation:'bridge',receipt:sent[0].receipt});
reply.then(result=>assert.equal(result.forwarded,true));
console.log('PASS Firefox tab/frame/current-origin and JSON bounds; allowed bridge delivered once');

(async()=>{
  await reply;
  nativeListener({type:'events',events:[{type:'failure',reason:'generic_challenge_failed'}]});
  await vm.runInContext('chain',context);
  const status=await listener({type:'status'},{url:browser.runtime.getURL('status.html')});
  assert.match(status,/kunde inte slutföra verifieringen/);
  assert.match(status,/bekräftar inte/);
  console.log('PASS explicit verifier failure without inventing credential rejection');
})().catch(error=>{console.error(error);process.exitCode=1;});
