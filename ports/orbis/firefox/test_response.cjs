const vm=require('node:vm'),fs=require('node:fs'),assert=require('node:assert/strict');
let listener,stream,sent=[],timer;
const context=vm.createContext({URL,TextDecoder,Uint8Array,active:{id:'owned',tab:7},permitted:u=>u.startsWith('https://apis.roblox.com/'),requestRoute:()=> 'captcha',send:m=>sent.push(m),setTimeout:fn=>{timer=fn;return 1;},clearTimeout(){},browser:{webRequest:{onHeadersReceived:{addListener:fn=>listener=fn},filterResponseData(){stream={writes:[],write:b=>stream.writes.push(Buffer.from(b)),close(){this.closed=true;},disconnect(){this.disconnected=true;}};return stream;}}}});
vm.runInContext(fs.readFileSync(__dirname+'/extension/response_trace.js','utf8'),context);
vm.runInContext('installResponseTrace(false)',context);
const good={tabId:7,statusCode:403,requestId:'fixture',url:'https://apis.roblox.com/captcha/test?token=secret'};
for(const request of [{...good,tabId:8},{...good,statusCode:200},{...good,url:'https://evil.test/captcha'}])listener(request);
assert.equal(stream,undefined);
listener(good);
const body=Buffer.from('{"errors":[{"code":7,"message":"Token Validation Failed"},{"code":8,"message":"secret-token"}]}');
for(const piece of [body.subarray(0,8),body.subarray(8)])stream.ondata({data:piece});
stream.onstop();assert.equal(Buffer.concat(stream.writes).toString(),body.toString());assert.equal(stream.closed,true);
assert.equal(JSON.stringify(sent[0].codes),'[7,8]');assert.equal(JSON.stringify(sent[0].messages),'["csrf_validation_failed"]');assert.equal(JSON.stringify(sent).includes('secret'),false);
sent=[];listener(good);stream.ondata({data:Buffer.alloc(65537)});assert.equal(stream.disconnected,true);assert.equal(sent[0].result,'too_large');assert.equal(stream.writes[0].length,65537);
sent=[];listener(good);timer();assert.equal(stream.disconnected,true);assert.equal(sent[0].result,'timeout');
console.log('PASS failed-response scope, chunk passthrough, code-only redaction, size limit and timeout');
for(const [value,expected] of [[{errorCode:17,errorMessage:'private-secret'},[17]],[{error:{code:18,message:'private-secret'}},[18]],[{challengeId:'private-secret',challengeType:'private-secret',challengeMetadata:'private-secret'},[]],[{errorCode:'private-secret'},[]]]){
  sent=[];listener(good);const raw=Buffer.from(JSON.stringify(value));stream.ondata({data:raw});stream.onstop();
  assert.equal(JSON.stringify(sent[0].codes),JSON.stringify(expected));
  assert.equal(JSON.stringify(sent).includes('private-secret'),false);
  assert.equal(Buffer.concat(stream.writes).toString(),raw.toString());
  assert.equal(sent[0].shape.root,'object');
}
console.log('PASS flat/nested errors and challenge-shaped replies without exporting string values');
