// Browser smoke for our generated registration page. Isolated local Chrome
// contexts represent two students. CDP uses pipes, not a listening debug port.
import {spawn} from 'node:child_process';
import {mkdir, mkdtemp, readFile, writeFile} from 'node:fs/promises';
import {dirname, resolve, join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {createInterface} from 'node:readline';
import assert from 'node:assert/strict';
import {createHash} from 'node:crypto';

const [hostPath, scratchPath, evidenceArg, photoMode] = process.argv.slice(2);
const nativeEvidence=evidenceArg==='-'?null:evidenceArg;
const checkPhotos=photoMode!=='logic-only';
const scratch=resolve(scratchPath);
await mkdir(scratch,{recursive:true});
const project=resolve(dirname(fileURLToPath(import.meta.url)),'..');
const catalog=JSON.parse((await readFile(join(project,'Content/Data/entrants.json'),'utf8')).replace(/^\uFEFF/,''));
const catalogPath=join(scratch,'catalog.tsv');
await writeFile(catalogPath,catalog.map(x=>[x.name,x.profile,x.gag].join('\t')).join('\n'),'utf8');
const photoFolder=resolve(process.env.ODD_PHONE_QA_PORTRAITS||join(project,'Content/Data/FestivalPortraits'));
const host=nativeEvidence?null:spawn(resolve(hostPath),[join(scratch,'smoke.odr'),photoFolder,catalogPath],{windowsHide:true,stdio:['pipe','pipe','inherit']});
const lines=host?createInterface({input:host.stdout})[Symbol.asyncIterator]():null;
const url=nativeEvidence?(await readFile(join(nativeEvidence,'phone-join.tmp'),'utf8')).trim():(await lines.next()).value;
assert(url && (url.startsWith('http://127.0.0.1:') || (nativeEvidence && url.startsWith('https://'))));
assert(/^\/r\/(?:[a-f0-9]{8}|[a-f0-9]{32})\/$/.test(new URL(url).pathname));
const internetRoom=/^\/r\/[a-f0-9]{32}\/$/.test(new URL(url).pathname);
const profile=await mkdtemp(join(scratch,'headless-'));
const chrome=spawn(process.env.ODD_TEST_CHROME||'C:/Program Files/Google/Chrome/Application/chrome.exe',[
  '--headless=new','--disable-background-networking','--disable-component-update','--disable-extensions',
  '--disable-sync','--no-first-run','--no-default-browser-check','--remote-debugging-pipe',
  '--user-data-dir='+profile,'about:blank'
],{windowsHide:true,stdio:['ignore','ignore','ignore','pipe','pipe']});
let nextId=1, bytes=Buffer.alloc(0);
const pending=new Map();
chrome.stdio[4].on('data',chunk=>{
  bytes=Buffer.concat([bytes,chunk]);
  let end;
  while((end=bytes.indexOf(0))>=0){
    const data=JSON.parse(bytes.subarray(0,end).toString('utf8'));bytes=bytes.subarray(end+1);
    if(!data.id||!pending.has(data.id))continue;
    const {accept,reject,timer}=pending.get(data.id);clearTimeout(timer);pending.delete(data.id);
    if(data.error)reject(new Error(data.error.message));else accept(data.result);
  }
});
function call(method,params={},sessionId=''){
  const id=nextId++;
  const packet={id,method,params};if(sessionId)packet.sessionId=sessionId;
  return new Promise((accept,reject)=>{
    const timer=setTimeout(()=>{pending.delete(id);reject(new Error(method+' timed out'));},18000);
    pending.set(id,{accept,reject,timer});
    chrome.stdio[3].write(JSON.stringify(packet)+'\0');
  });
}
const delay=ms=>new Promise(done=>setTimeout(done,ms));
async function js(session,expression){
  const result=await call('Runtime.evaluate',{expression,returnByValue:true,awaitPromise:true},session);
  if(result.exceptionDetails)throw Error(result.exceptionDetails.exception?.description||result.exceptionDetails.text);
  return result.result.value;
}
async function until(session,expression){
  const deadline=Date.now()+10000;
  while(Date.now()<deadline){
    try{if(await js(session,expression))return;}catch{}
    await delay(45);
  }
  const details=await js(session,"({notice:document.getElementById('notice')?.textContent,picked:document.getElementById('picked')?.textContent,name:document.getElementById('horse')?.value,confirm:document.getElementById('confirm')?.disabled})");
  await picture(session,'check-failed.png');
  throw Error('View did not reach '+expression+' '+JSON.stringify(details));
}
async function tab(){
  const {browserContextId}=await call('Target.createBrowserContext');
  const {targetId}=await call('Target.createTarget',{url:'about:blank',browserContextId});
  const {sessionId}=await call('Target.attachToTarget',{targetId,flatten:true});
  await call('Emulation.setDeviceMetricsOverride',{width:390,height:844,deviceScaleFactor:1,mobile:true},sessionId);
  await call('Emulation.setTouchEmulationEnabled',{enabled:true,maxTouchPoints:1},sessionId);
  await call('Page.navigate',{url},sessionId);
  await until(sessionId,"document.querySelectorAll('.entry').length===15 && !document.querySelector('.entry').disabled");
  return sessionId;
}
async function tap(session,selector){
  const el=JSON.stringify(selector);
  const {x,y}=await js(session,`(() => { const e=document.querySelector(${el});e.scrollIntoView({block:'center'});const b=e.getBoundingClientRect();return {x:b.x+b.width/2,y:b.y+b.height/2} })()`);
  await call('Input.dispatchTouchEvent',{type:'touchStart',touchPoints:[{x,y}]},session);
  await call('Input.dispatchTouchEvent',{type:'touchEnd',touchPoints:[]},session);
}
async function picture(session,name){
  if(!checkPhotos)return;
  await js(session,"Promise.all([...document.images].filter(i=>!i.hidden&&i.src&&i.getBoundingClientRect().top<innerHeight+80&&i.getBoundingClientRect().bottom>0).map(i=>i.decode())).then(()=>true)");
  await js(session,"new Promise(done=>requestAnimationFrame(()=>requestAnimationFrame(()=>done(true))))");
  const {data}=await call('Page.captureScreenshot',{format:'png',captureBeyondViewport:false},session);
  await writeFile(join(scratch,name),Buffer.from(data,'base64'));
}
try {
  const sessions=await Promise.all([tab(),tab()]);
  const first=sessions[0];
  const titles=await Promise.all(sessions.map(session=>js(session,
    "({tab:document.title,header:document.querySelector('header strong').innerText})")));
  for(const title of titles){
    assert.equal(title.header,'SW Night Derby');
    assert.equal(title.tab,'출전 등록 · SW Night Derby');
  }
  const expected=catalog.map(entry=>entry.name);
  const displayed=await js(first,"[...document.querySelectorAll('li .type')].map(t=>t.firstChild.textContent)");
  assert.deepEqual(displayed,expected);
  assert.equal(displayed[0],'초밥걸음 삼관마');
  assert.equal(displayed[11],'드럼통 종이말');
  assert.equal(displayed.length,15);assert.equal(new Set(displayed).size,15);
  assert.deepEqual(await js(first,"[...document.querySelectorAll('li .move')].map(t=>t.textContent)"),catalog.map(entry=>entry.gag));
  let matched=0;
  if(checkPhotos){
    await until(first,"document.querySelectorAll('.thumb img').length===15");
    const [photoWidth,photoHeight]=internetRoom?[560,420]:[960,720];
    assert(await js(first,`Promise.all([...document.querySelectorAll('.thumb img')].map(async i=>{i.loading='eager';await i.decode();return i.naturalWidth===${photoWidth} && i.naturalHeight===${photoHeight}})).then(s=>s.every(Boolean))`));
    const receiptPath=process.env.ODD_PHONE_QA_PORTRAIT_RECEIPT||join(project,'Docs/Event/FestivalPortraits.json');
    const published=JSON.parse((await readFile(receiptPath,'utf8')).replace(/^\uFEFF/,''));
    const received=await js(first,"Promise.all([...document.querySelectorAll('.thumb img')].map(async img=>{const r=await fetch(img.src);if(!r.ok)throw Error('Photo request failed');const hash=await crypto.subtle.digest('SHA-256',await r.arrayBuffer());return [...new Uint8Array(hash)].map(v=>v.toString(16).padStart(2,'0')).join('')}))");
    assert.deepEqual(published.map(row=>row.type),expected);
    const expectedBytes=internetRoom?await Promise.all(catalog.map(async(_,i)=>
      createHash('sha256').update(await readFile(join(project,'RegistrationRelay/assets',i+'.jpg'))).digest('hex'))):
      published.map(row=>row.sha256.toLowerCase());
    assert.deepEqual(received,expectedBytes);
    matched=received.length;
    for(const width of [320,390,768,1280]){
      await call('Emulation.setDeviceMetricsOverride',{width,height:844,deviceScaleFactor:1,mobile:true},first);
      assert(await js(first,`document.documentElement.scrollWidth<=innerWidth && [...document.querySelectorAll('.thumb img')].every(i=>{
        const r=i.getBoundingClientRect();return getComputedStyle(i).objectFit==='contain' && r.width>120 && Math.abs(r.width/r.height-4/3)<.02})`));
    }
    await call('Emulation.setDeviceMetricsOverride',{width:390,height:844,deviceScaleFactor:1,mobile:true},first);
  }
  await picture(first,'01-field.png');
  await js(first,"document.querySelector('li:nth-child(6)').scrollIntoView({block:'start'})");await picture(first,'01-middle.png');
  await js(first,"document.querySelector('li:last-child').scrollIntoView({block:'center'})");await picture(first,'01-last.png');
  await Promise.all(sessions.map(s=>tap(s,'li:nth-child(13) button')));
  await Promise.all(sessions.map(s=>until(s,"document.querySelector('#picked').textContent.startsWith('13') || !!document.querySelector('li:nth-child(13) .taken:disabled')")));
  const owners=await Promise.all(sessions.map(s=>js(s,"document.querySelector('#picked').textContent.startsWith('13')")));
  assert.equal(owners.filter(Boolean).length,1);
  const a=sessions[owners.indexOf(true)],b=sessions[owners.indexOf(false)];
  await until(a,"document.getElementById('picked').textContent.startsWith('13') && !document.getElementById('horse').disabled && !document.getElementById('confirm').disabled");
  await until(b,"document.querySelector('li:nth-child(13) button').disabled");
  await tap(a,'#horse');await call('Input.insertText',{text:'눈꽃 질주'},a);
  await until(a,"document.getElementById('horse').value==='눈꽃 질주'");
  await tap(a,'#confirm');
  await until(a,"document.getElementById('confirm').textContent==='이름 변경'");
  if(internetRoom){
    await until(b,"document.querySelector('li:nth-child(13) .status')?.textContent==='선택됨'");
    assert(await js(b,"!document.querySelector('li:nth-child(13) .owner')"));
  }else await until(b,"document.querySelector('li:nth-child(13) .owner')?.textContent==='눈꽃 질주'");
  await js(a,'window.scrollTo(0,0)');await picture(a,'02-confirmed.png');
  await tap(b,'li:nth-child(15) button');
  await until(b,"document.getElementById('picked').textContent.startsWith('15') && !document.querySelector('#horse').disabled");
  await tap(b,'#horse');
  await call('Input.insertText',{text:'종강 열차'},b);
  await until(b,"document.querySelector('#horse').value==='종강 열차'");
  await tap(b,'#confirm');
  await until(a,"document.querySelector('#count').textContent.startsWith('2 / ')");
  await tap(b,'details summary');await tap(b,'#large');await tap(b,'#contrast');
  assert(await js(b,"document.body.classList.contains('large')&&document.body.classList.contains('contrast')"));
  assert(await js(a,"!document.body.classList.contains('large')&&!document.body.classList.contains('contrast')"));
  await call('Page.reload',{},b);
  await until(b,"document.body.classList.contains('large')&&document.querySelector('#horse').value==='종강 열차'");
  await js(b,"document.querySelector('details').open=true;document.querySelector('.prefs').scrollIntoView({block:'end'})");
  await picture(b,'04-personal.png');
  if(nativeEvidence){
    await writeFile(join(nativeEvidence,'phone-freeze.signal'),'Ready to start the normal heat.\n');
  }else{
    host.stdin.write('freeze\n');assert.equal((await lines.next()).value,'OK');
  }
  await until(a,"document.getElementById('release').disabled&&document.querySelector('#intro').textContent.includes('마감')");
  await until(a,"document.getElementById('picked').textContent.startsWith('1번')&&document.querySelectorAll('li').length===2");
  await until(b,"document.getElementById('picked').textContent.startsWith('2번')");
  await js(a,'window.scrollTo(0,0)');await picture(a,'03-frozen.png');
  for(const session of sessions){
    const phone=await js(session,`({
      intro:document.querySelector('#intro').textContent,
      media:[...document.querySelectorAll('video,canvas,iframe')].map(e=>{
        const r=e.getBoundingClientRect();return {tag:e.tagName,width:r.width,height:r.height,display:getComputedStyle(e).display}
      }),
      admin:[...document.querySelectorAll('button')].some(b=>['운영진 관리','출전자 소개 시작'].includes(b.textContent.trim()))
    })`);
    assert(phone.intro.includes('행사장') && !phone.admin &&
      phone.media.every(e=>e.display==='none' || e.width<=2 || e.height<=2),JSON.stringify(phone));
  }
  if(nativeEvidence)await writeFile(join(nativeEvidence,'phone-done.signal'),'Both clients received official bib numbers.\n');
  const receipt={browser:'Chrome',viewport:[390,844],separateBrowserContexts:2,packagedWindowsGame:Boolean(nativeEvidence),displayedTypes:displayed,signatureMovesShown:displayed.length,galleryPhotosDecoded:matched,photoDimensions:matched?[960,720]:null,wholePortraitsAtWidths:matched?[320,390,768,1280]:[],servedJpegsMatchingNativePortraitReceipt:matched,simultaneousTouchesOnSameEntrant:2,ownersAfterConflict:1,otherChoiceDisabled:true,confirmedCustomNames:2,personalSettingsRestored:true,otherDeviceUnaffected:true,finalBibs:[1,2]};
  receipt.titles=titles;
  receipt.selectedTypes=[13,15];
  if(internetRoom && matched){
    receipt.photoDimensions=[560,420];
    delete receipt.servedJpegsMatchingNativePortraitReceipt;
    receipt.servedJpegsMatchingMobileWebAssets=matched;
  }
  receipt.joinUrlSha256=createHash('sha256').update(url).digest('hex');
  receipt.phoneShowsRegistrationOnly=true;
  await writeFile(join(scratch,'browser-checks.json'),JSON.stringify(receipt,null,2)+'\n');
  console.log('PASS two mobile viewports, '+matched+' verified original portraits, one winner of simultaneous touch, two Korean names, independent preferences and matching compact final bibs.');
}finally{
  try{await call('Browser.close');}catch{}
  if(host)host.stdin.end('exit\n');
}
