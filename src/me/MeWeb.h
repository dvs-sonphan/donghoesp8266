// Web page for controlling Mè (served at /me, talks to /api/me). Stored in flash.
#pragma once
#include <Arduino.h>

static const char ME_HTML[] PROGMEM = R"rawliteral(<!DOCTYPE html>
<html lang="vi"><head><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>Mè</title>
<style>
:root{--bg:#14161a;--card:#1f232a;--line:#2e333c;--text:#eef0f3;--mute:#9aa3af;--acc:#ffb547;--ok:#4cd18a}
*{box-sizing:border-box}
body{margin:0;padding:16px;background:var(--bg);color:var(--text);font:16px/1.4 system-ui,-apple-system,"Segoe UI",Roboto,sans-serif;max-width:560px;margin-inline:auto}
h1{font-size:28px;margin:4px 0 2px}
h2{font-size:15px;text-transform:uppercase;letter-spacing:.06em;color:var(--mute);margin:22px 0 8px}
.st{color:var(--mute);min-height:44px}
.st b{color:var(--text);font-weight:600}
.card{background:var(--card);border:1px solid var(--line);border-radius:14px;padding:14px}
.acts{display:grid;grid-template-columns:repeat(3,1fr);gap:10px}
.act{background:var(--card);border:1px solid var(--line);border-radius:16px;color:var(--text);padding:14px 4px;font-size:15px;cursor:pointer;display:flex;flex-direction:column;align-items:center;gap:4px}
.act span{font-size:34px;line-height:1}
.act:active{transform:scale(.96);border-color:var(--acc)}
.seg{display:flex;flex-wrap:wrap;gap:6px;margin:6px 0 12px}
.seg button{flex:1 1 auto;min-width:52px;padding:10px 8px;border-radius:10px;border:1px solid var(--line);background:#262b33;color:var(--text);font-size:14px;cursor:pointer}
.seg button.on{background:var(--acc);color:#1b1300;border-color:var(--acc);font-weight:600}
label.row{display:flex;justify-content:space-between;align-items:center;gap:10px;padding:8px 0;border-top:1px solid var(--line)}
label.row:first-child{border-top:0}
input[type=range]{width:55%}
input[type=time],select{background:#262b33;color:var(--text);border:1px solid var(--line);border-radius:8px;padding:6px;font-size:15px}
.small{font-size:13px;color:var(--mute)}
a{color:var(--acc)}
.toast{position:fixed;left:50%;bottom:calc(16px + env(safe-area-inset-bottom,0px));transform:translateX(-50%);background:#000c;padding:8px 14px;border-radius:20px;opacity:0;transition:opacity .2s}
.toast.show{opacity:1}
</style></head><body>
<h1>🐱 Mè</h1>
<div class="st" id="st">Đang kết nối…</div>

<h2>Chơi với Mè</h2>
<div class="acts">
<button class="act" onclick="act('call')"><span>📣</span>Gọi Mè</button>
<button class="act" onclick="act('pet')"><span>🤚</span>Vuốt ve</button>
<button class="act" onclick="act('feed')"><span>🐟</span>Cho ăn</button>
<button class="act" onclick="act('litter')"><span>🚽</span>Đi vệ sinh</button>
<button class="act" onclick="act('play')"><span>🧶</span>Chơi</button>
<button class="act" onclick="act('sleep')"><span>😴</span>Ru ngủ</button>
<button class="act" onclick="act('wake')"><span>☀️</span>Đánh thức</button>
<button class="act" onclick="act('walk')"><span>🐾</span>Đi dạo</button>
<button class="act" onclick="act('jump')"><span>⬆️</span>Nhảy cao</button>
<button class="act" onclick="act('hop')"><span>↔️</span>Nhảy tới lui</button>
<button class="act" onclick="act('zoom')"><span>💨</span>Chạy vòng</button>
<button class="act" onclick="act('peek')"><span>🙈</span>Trốn tìm</button>
<button class="act" onclick="act('bow')"><span>🎾</span>Rủ chơi</button>
<button class="act" onclick="act('butterfly')"><span>🦋</span>Con bướm</button>
<button class="act" onclick="act('leap')"><span>🦘</span>Nhảy ra vào</button>
<button class="act" onclick="act('cross')"><span>🚶</span>Đi ngang qua</button>
<button class="act" onclick="act('pounce')"><span>🐭</span>Vồ mồi</button>
</div>
<div class="seg" style="margin-top:10px"><button onclick="act('free')">🌿 Để Mè tự chơi</button></div>

<h2>Quạt của Mè</h2>
<div class="card">
<div class="small">Tốc độ</div>
<div class="seg" id="fanSp"></div>
<div class="small">Mẫu quạt</div>
<div class="seg" id="fanMd"></div>
<div class="small" id="fanInfo"></div>
</div>

<h2>Tiếng kêu</h2>
<div class="card">
<div class="seg" id="snd"></div>
<label class="row">Bật tiếng <input type="checkbox" id="sound"></label>
<label class="row">Âm lượng <input type="range" id="volume" min="1" max="3"></label>
<label class="row">Giờ yên lặng từ <input type="time" id="quietFrom"></label>
<label class="row">đến <input type="time" id="quietTo"></label>
<div class="small">Trong giờ yên lặng Mè không tự kêu; nút bấm ở trên vẫn kêu nếu bật tiếng.</div>
</div>

<h2>Màn hình &amp; pin</h2>
<div class="card">
<div class="seg" id="scr"></div>
<label class="row">Ban ngày (6–18h) <input type="range" id="blDay" min="5" max="100"></label>
<label class="row">Buổi tối (18–22h) <input type="range" id="blEvening" min="5" max="100"></label>
<label class="row">Ban đêm (22–6h) <input type="range" id="blNight" min="0" max="100"></label>
<label class="row">Khi Mè ngủ, giảm còn <input type="range" id="blSleep" min="0" max="100"></label>
<label class="row">Giảm sáng khi Mè ngủ <input type="checkbox" id="sleepDim"></label>
<label class="row">Tắt màn hình khi Mè ngủ đêm <input type="checkbox" id="nightOff"></label>
<div class="small">Màn hình LCD: tốn pin là do đèn nền, không phải do màu nền sáng hay tối. Giảm đèn nền mới tiết kiệm pin. Nhấn nút trên đồng hồ để bật lại màn hình.</div>
</div>

<h2>Nâng cao</h2>
<div class="card">
<select id="clip" style="width:100%"></select>
<div class="seg"><button onclick="playClip()">▶ Diễn đoạn này</button></div>
<div class="small" id="sys"></div>
</div>
<p class="small"><a href="/">⏰ Báo thức &amp; vị trí</a> · <a href="/write">✏️ Tập viết</a></p>
<div class="toast" id="toast"></div>

<script>
const $=id=>document.getElementById(id);
const POSE={SIT:'đang ngồi',LOAF:'đang nằm',CURL:'đang ngủ',CURL_R:'đang ngủ',STAND:'đang đứng'};
const PH={NIGHT:'đêm',WAKEUP:'thức dậy',BREAKFAST:'bữa sáng',ACTIVE:'giờ chơi',GROOMREST:'chải lông',NAP:'ngủ trưa',EXPLORE:'khám phá',DINNER:'bữa tối',EVENING:'buổi tối',WINDDOWN:'chuẩn bị ngủ','?':'chưa có giờ'};
const FAN={wall:'Treo tường',ceil:'Trần',desk:'Bàn',box:'Hộp'};
const SND=[['meow','Meo~'],['mew','Mew'],['trill','Rừ-ừ'],['purr','Gừ gừ'],['yawn','Ngáp'],['nom','Măm măm'],['sneeze','Hắt xì'],['surprise','Giật mình'],['aaa','Aaa quạt']];
const SCR=[['me','🐱 Mè'],['clock','⏰ Đồng hồ'],['off','🌙 Tắt màn']];
let S=null,fans=[],busy=false,tmr;
function toast(t){const e=$('toast');e.textContent=t;e.classList.add('show');clearTimeout(e._t);e._t=setTimeout(()=>e.classList.remove('show'),1500)}
async function post(o){try{const r=await fetch('/api/me',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(o)});if(!r.ok)throw 0;toast('✓');setTimeout(load,300)}catch(e){toast('Không gửi được')}}
function act(a){post({act:a})}
function playClip(){post({clip:$('clip').value})}
function seg(el,items,cur,fn){el.innerHTML='';for(const[v,t]of items){const b=document.createElement('button');b.textContent=t;if(String(v)===String(cur))b.className='on';b.onclick=()=>fn(v);el.appendChild(b)}}
function hm(m){return String(m/60|0).padStart(2,'0')+':'+String(m%60).padStart(2,'0')}
function mins(v){const[a,b]=v.split(':');return(+a)*60+(+b)}
function render(){
 if(!S||!S.ok){$('st').textContent='Mè chưa chạy (thiếu me.pak?)';return}
 const f=S.fan;
 let t='Mè <b>'+(POSE[S.pose]||S.pose)+'</b> · '+(PH[S.phase]||S.phase);
 if(f.speed)t+=' · quạt số <b>'+f.speed+'</b>'+(f.onMe?' thổi vào Mè':'');
 if(f.hi!==undefined)t+=' · cảm giác <b>'+f.hi+'°C</b>';
 if(S.hold)t+='<br><span class="small">Mè đang nghe lời bạn ('+Math.max(0,S.holdS)+' s nữa)</span>';
 $('st').innerHTML=t;
 seg($('fanSp'),[['auto','Tự động'],[0,'Tắt'],[1,'1'],[2,'2'],[3,'3']],f.auto?'auto':f.speed,v=>post({fan:v}));
 seg($('fanMd'),[['auto','Theo ngày']].concat(fans.map((n,i)=>[i,FAN[n]||n])),f.modelAuto?'auto':f.model,v=>post({model:v}));
 $('fanInfo').textContent='Hôm nay: quạt '+(FAN[f.modelName]||f.modelName)+(S.quiet?' · đang giờ yên lặng':'');
 seg($('scr'),SCR,S.screen,v=>post({screen:v}));
 if(!busy){const c=S.cfg;for(const k of['blDay','blEvening','blNight','blSleep','volume'])$(k).value=c[k];
  for(const k of['sleepDim','nightOff','sound'])$(k).checked=c[k];$('quietFrom').value=hm(c.quietFrom);$('quietTo').value=hm(c.quietTo)}
 $('sys').textContent='Đèn nền '+S.bl+'% · heap '+S.heap+' B · chạy '+Math.round(S.up/60)+' phút';
}
async function load(){try{S=await(await fetch('/api/me')).json();render()}catch(e){$('st').textContent='Mất kết nối…'}}
async function init(){
 try{const l=await(await fetch('/api/me/clips')).json();fans=l.pop();
  $('clip').innerHTML=l.map(c=>'<option value="'+c[0]+'">'+c[0]+' ('+c[1]+')</option>').join('')}catch(e){}
 seg($('snd'),SND,'',v=>post({sound:v}));
 for(const k of['blDay','blEvening','blNight','blSleep','volume','sleepDim','nightOff','sound','quietFrom','quietTo']){
  const e=$(k);e.addEventListener('input',()=>{busy=true});e.addEventListener('change',saveCfg)}
 load();setInterval(load,2500);
}
function saveCfg(){clearTimeout(tmr);tmr=setTimeout(()=>{const c={};
 for(const k of['blDay','blEvening','blNight','blSleep','volume'])c[k]=+$(k).value;
 for(const k of['sleepDim','nightOff','sound'])c[k]=$(k).checked;
 c.quietFrom=mins($('quietFrom').value);c.quietTo=mins($('quietTo').value);
 busy=false;post({cfg:c})},250)}
init();
</script></body></html>)rawliteral";
