// Adapter policy only; test_firefox.py verifies the real compartment boundary.
const vm=require('node:vm'),fs=require('node:fs'),assert=require('node:assert/strict');
async function check(feature, id, forwarded, expected) {
  const answers=[], sent=[];
  const page={navigator:{},Roblox:{Hybrid:{Bridge:{nativeCallback:(...args)=>answers.push(args)}}}};
  const context=vm.createContext({window:{wrappedJSObject:page},TextEncoder,
    cloneInto:x=>x,exportFunction:x=>x,CORDIAL_WEB_UA:'fixture',
    browser:{runtime:{sendMessage:async m=>{sent.push(m);return {forwarded};}}}});
  vm.runInContext(fs.readFileSync(__dirname+'/extension/content.js','utf8'),context);
  const command=JSON.stringify({moduleID:'Navigation',functionName:'navigateToFeature',params:{params:{feature}},callbackID:id});
  page.__globalRobloxAndroidBridge__.executeRoblox(command);
  await new Promise(resolve=>setImmediate(resolve));
  assert.equal(sent.length,1);assert.equal(sent[0].payload,command);
  assert.equal(answers.length,expected);
  if(expected){assert.equal(answers[0][0],id);assert.equal(answers[0][1],true);assert.equal(Object.keys(answers[0][2]).length,0);}
}
(async()=>{
  await check('CaptchaShown','fixture',true,1);
  await check('CaptchaSuccess','quote";never-code()',true,1);
  await check('GenericChallengeCompleted','fixture',true,0);
  await check('CaptchaShown','fixture',false,0);
  for(const id of ['',7,'line\nbreak','x'.repeat(1025),'é'.repeat(513)])await check('CaptchaShown',id,true,0);
  console.log('PASS narrow lifecycle acknowledgements, delivery gate, byte bounds and data-only callback IDs');
})().catch(error=>{console.error(error);process.exitCode=1;});
