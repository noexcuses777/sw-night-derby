#pragma once

namespace derby::event {
inline constexpr char ParticipantPage[] = R"DERBY(<!doctype html>
<html lang="ko"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1,viewport-fit=cover"><meta name="theme-color" content="#102c29">
<title>출전 등록 · SW Night Derby</title>
<style>
:root{--night:#102c29;--pine:#17483b;--paper:#f6f4eb;--ink:#142c26;--muted:#4d655b;--gold:#dcb868;--line:#c9cec1;font:16px/1.5 "Malgun Gothic","Apple SD Gothic Neo",system-ui,sans-serif;color:var(--ink);background:var(--paper)}
*{box-sizing:border-box}body,h1,h2,p,form,ol{margin:0}button,input{font:inherit}button{cursor:pointer}button:disabled{cursor:default}button:focus-visible,input:focus-visible,summary:focus-visible{outline:3px solid #a65b08;outline-offset:3px}[hidden]{display:none!important}
header{background:var(--night);color:var(--paper);border-bottom:3px solid var(--gold);padding:15px max(18px,calc((100% - 1180px)/2));display:flex;align-items:center;justify-content:space-between;gap:12px}header strong{font:italic 700 clamp(21px,4.8vw,29px)/1 Georgia,serif;letter-spacing:-.035em}header span{font-size:13px;font-weight:650;color:#e6dfc9}
main{width:min(100%,1216px);margin:auto;padding:clamp(24px,4vw,48px) 18px 48px}h1{font-size:clamp(32px,6vw,51px);letter-spacing:-.07em;line-height:1.12}h2{font-size:clamp(20px,2.6vw,28px);letter-spacing:-.055em}#intro{color:var(--muted);margin-top:9px;max-width:43em;word-break:keep-all}.tools{margin-top:23px;padding:0 0 8px;border-bottom:2px solid var(--pine);display:flex;align-items:baseline;justify-content:space-between;gap:8px}.tools span{color:var(--pine);font-size:.88em;font-weight:700;font-variant-numeric:tabular-nums}
.list{display:grid;grid-template-columns:repeat(auto-fit,minmax(min(100%,215px),1fr));gap:16px;margin-top:15px;padding:0;list-style:none}.entry{position:relative;display:flex;flex-direction:column;width:100%;height:100%;color:inherit;text-align:left;padding:0;background:#fffefa;border:1px solid #bcc5b7;border-radius:9px;overflow:hidden;box-shadow:0 3px 9px #0e271011}.entry:enabled:hover{border-color:var(--pine);box-shadow:0 5px 15px #10382a24}.thumb{width:100%;aspect-ratio:4/3;background:#d6ded0;display:grid;place-items:center}.thumb img,.preview{display:block;width:100%;height:100%;object-fit:contain}.meta{display:flex;align-items:center;justify-content:space-between;gap:3px;width:100%;padding:9px 12px 3px}.bib{font:italic 700 20px/1.1 Georgia,serif;font-variant-numeric:tabular-nums;color:var(--pine)}.status{font-size:12px;font-weight:700;white-space:nowrap;color:#315f49}.type{display:flex;flex-direction:column;padding:0 12px 12px;font-size:clamp(16px,2.2vw,20px);font-weight:750;line-height:1.32;letter-spacing:-.035em;word-break:keep-all;overflow-wrap:anywhere}.move,.owner{font-size:.75em;letter-spacing:0;font-weight:500;color:var(--muted);margin-top:4px}.mine{border:2px solid var(--pine)}.mine .status{color:#174f3d}.taken{background:#e5e7dd}.taken .status{color:#745539}.taken .thumb{opacity:.76}
#formcard{display:grid;grid-template-columns:minmax(0,1fr) minmax(0,1fr);align-items:center;margin-top:22px;color:var(--paper);background:var(--night);border-radius:10px;overflow:hidden}.preview{height:auto;aspect-ratio:4/3;background:#234039}.selection-body{padding:clamp(15px,3vw,32px)}.selection-body:only-child,#formcard:has(.preview[hidden]) .selection-body{grid-column:1/-1}#bio{color:#d0dfd5;margin:5px 0 12px;word-break:keep-all}.actions{display:flex;flex-wrap:wrap;gap:8px}.actions button{border:1px solid #7b9687;background:transparent;color:#fff;border-radius:5px;padding:9px 16px}.actions .primary{background:#eed096;color:#153027;border-color:#eed096;font-weight:700}label{display:block;margin-bottom:4px;font-size:.9em;font-weight:650}#horse{width:100%;font-size:16px;background:#fffdf5;border:1px solid var(--line);border-radius:5px;padding:10px;margin-bottom:8px}#notice{margin:10px 0;color:#744217;font-weight:650}#notice:empty{display:none}.prefs{margin-top:24px;border-top:1px solid var(--line);padding-top:14px}.prefs summary{cursor:pointer;font-weight:700}.prefs label{display:flex;align-items:center;gap:8px;margin:11px 0}.prefs input{width:20px;height:20px}
body.large{font-size:20px}body.large .type{font-size:1.08em}body.large .status{font-size:.76em}body.contrast{--pine:#003722;--paper:white;--muted:#25392d;--ink:#080f09;--night:#071810;--line:#657567}body.contrast .entry{border:2px solid #27382b}body.contrast .taken .thumb{opacity:1}body.contrast .mine{outline:3px solid #003722}
@media(max-width:720px){.list{grid-template-columns:repeat(3,minmax(0,1fr));gap:10px}}@media(max-width:560px){main{padding-left:14px;padding-right:14px}.list{grid-template-columns:repeat(2,minmax(0,1fr))}#formcard{grid-template-columns:1fr}#formcard .preview{max-height:280px}.meta{padding:8px 8px 3px}.type{padding:0 8px 10px}.status{font-size:11px}}@media(max-width:320px){.list,body.large .list{grid-template-columns:1fr}}
</style></head><body><header><strong>SW Night Derby</strong><span>참가자 화면</span></header>
<main><h1>출전 등록</h1><p id="intro">출전할 말을 선택하고 경주에서 사용할 이름을 지어 주세요.</p>
<section id="formcard" hidden><img class="preview" id="preview" alt="" hidden><div class="selection-body"><h2 id="picked"></h2><p id="bio"></p><form id="nameform"><label for="horse">내 말 이름</label><input id="horse" name="horse" placeholder="1~16글자" maxlength="32" autocomplete="off" enterkeyhint="done"><div class="actions"><button class="primary" id="confirm">이름 확정</button><button type="button" id="release">선택 해제</button></div></form></div></section>
<p role="status" aria-live="polite" id="notice">행사장에 연결 중입니다.</p><div class="tools"><h2>출전마 선택</h2><span id="count"></span></div><ol id="roster" class="list"></ol><details class="prefs"><summary>내 화면 설정</summary><label><input type="checkbox" id="large">큰 글씨</label><label><input type="checkbox" id="contrast">높은 대비</label></details></main><script>
'use strict';
const $=s=>document.getElementById(s),num=n=>String(n+1).padStart(2,'0');
const preview=$('preview');
for(const key of ['large','contrast']){
 const box=$(key);
 try{box.checked=localStorage.getItem('odd-derby-'+key)==='1'}catch{}
 document.body.classList.toggle(key,box.checked);
 box.onchange=()=>{document.body.classList.toggle(key,box.checked);try{localStorage.setItem('odd-derby-'+key,box.checked?'1':'0')}catch{}};
}
let state=null,myKind=-1,working=false,connected=false,events=null,requestNo=0,editing=false;
function note(s){$('notice').textContent=s}
function repaint(s){
 if(state&&s.revision<state.revision)return;
 state=s;const mine=s.horses.find(x=>x.mine),ready=s.horses.filter(x=>x.status==='ready').length,held=s.horses.filter(x=>x.status==='held').length;
 $('count').textContent=ready+' / '+s.capacity+'명 확정'+(held?' · '+held+'명 선택 중':'');
 $('intro').textContent=s.frozen?'접수가 마감됐습니다. 행사장 중계 화면에서 내 말의 번호를 찾아보세요.':'말을 고르고 경주에서 사용할 이름을 지어 주세요. 등번호는 접수 마감 때 정해집니다.';
 $('formcard').hidden=!mine;
 if(mine){$('nameform').hidden=s.frozen;$('picked').textContent=s.frozen?String(mine.bib)+'번  '+mine.name:num(mine.kind)+'  '+mine.type;$('bio').textContent=(s.frozen?mine.type+' · ':'')+(mine.move?mine.move+' · ':'')+mine.bio;
  preview.hidden=!mine.portrait||(s.frozen&&mine.bib!==mine.kind+1);if(!preview.hidden&&preview.dataset.kind!==String(mine.kind)){preview.dataset.kind=mine.kind;preview.src='portrait/'+mine.kind+'.jpg';preview.alt=mine.type+' 경기장 모습'}
  if(myKind!==mine.kind||(!editing&&document.activeElement!==$('horse')))$('horse').value=mine.name;
  $('horse').disabled=s.frozen||working;$('confirm').disabled=s.frozen||working;$('release').disabled=s.frozen||working;
  $('confirm').textContent=mine.status==='ready'?'이름 변경':'이름 확정';
 }
 myKind=mine?mine.kind:-1;
 const viewKey=[s.revision,working,connected].join('/');if(roster.dataset.viewKey===viewKey)return;
 roster.dataset.viewKey=viewKey;
 const fragment=document.createDocumentFragment();
 for(const h of s.horses){if(s.frozen&&!h.bib)continue;const li=document.createElement('li'),btn=document.createElement('button'),bib=document.createElement('span'),title=document.createElement('span'),label=document.createElement('small'),own=document.createElement('small');
  const taken=h.status!=='free';btn.type='button';btn.className='entry'+(h.mine?' mine':taken?' taken':'');btn.disabled=working||!connected||s.frozen||(taken&&!h.mine)||(!mine&&!taken&&ready+held>=s.capacity);
  bib.className='bib';bib.textContent=num(h.bib?h.bib-1:h.kind);title.className='type';title.textContent=h.type;label.className='status';
  const meta=document.createElement('span');meta.className='meta';meta.append(bib,label);
  if(h.portrait&&(!s.frozen||h.bib===h.kind+1)){const art=document.createElement('span');art.className='thumb';const img=document.createElement('img');img.alt='';img.loading='lazy';img.src='portrait/'+h.kind+'.jpg';art.append(img);btn.append(art);btn.classList.add('has-photo')}
  if(h.move){const move=document.createElement('small');move.className='move';move.textContent=h.move;title.append(move)}
  label.textContent=h.mine?'내 말':h.status==='ready'?'선택됨':h.status==='held'?'다른 참가자 선택 중':'선택';
  if(h.name){own.className='owner';own.textContent=h.name;title.append(own)}
  btn.append(meta,title);btn.onclick=()=>h.mine?$('horse').focus():act('reserve',{kind:h.kind});li.append(btn);fragment.append(li);
 }
 $('roster').replaceChildren(fragment);
 if(s.frozen)note('출전 명단이 확정되었습니다.');
}
async function act(action,data){
 if(working||!connected)return;working=true;const prior=state;if(prior)repaint(prior);
 try{const r=await fetch(action,{method:'POST',headers:{'Content-Type':'application/x-www-form-urlencoded'},body:new URLSearchParams(data),cache:'no-store'});const obj=await r.json();
  if(!r.ok){note(obj.error||'등록 현황을 다시 확인해 주세요.');await refresh();return}
  editing=false;working=false;repaint(obj);
  note(action==='reserve'?'내 말 이름을 2분 안에 확정해 주세요.':action==='confirm'?'이 이름으로 출전 등록했습니다.':'선택을 해제했습니다.');
  if(action==='reserve'){$('horse').focus();$('formcard').scrollIntoView({block:'center'})}
 }catch(e){note('연결이 끊겼습니다. 같은 행사장 Wi-Fi인지 확인해 주세요.')}finally{working=false;if(state)repaint(state)}
}
async function refresh(){const n=++requestNo;try{const r=await fetch('state',{cache:'no-store'});if(!r.ok)throw Error();const s=await r.json();if(n!==requestNo)return;connected=true;repaint(s)}catch(e){connected=false;if(state)repaint(state);note('행사장 연결을 기다리고 있습니다.')}}
$('horse').addEventListener('input',()=>editing=true);
$('nameform').onsubmit=e=>{e.preventDefault();const name=$('horse').value.trim();if(!name||[...name].length>16){note('말 이름을 1~16글자로 입력해 주세요.');return}act('confirm',{name})};
$('release').onclick=()=>act('release',{});
async function join(){await refresh();if(connected&&state&&!state.frozen)note('');if(!window.EventSource){setInterval(refresh,700);return}
 events=new EventSource('events'); events.addEventListener('roster',e=>{try{connected=true;repaint(JSON.parse(e.data))}catch(_){refresh()}});
 events.onerror=()=>{connected=false;if(state)repaint(state);note('연결을 다시 시도하고 있습니다.')};events.onopen=()=>{connected=true;note('');if(state)repaint(state)};
}
document.addEventListener('visibilitychange',()=>{if(!document.hidden)refresh()});join();
</script></body></html>)DERBY";
}
