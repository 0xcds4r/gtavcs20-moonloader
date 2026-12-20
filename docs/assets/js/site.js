(()=>{
const $=(s,r=document)=>r.querySelector(s),$$=(s,r=document)=>[...r.querySelectorAll(s)];
const esc=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const ru=document.documentElement.lang==='ru',base=document.body.dataset.base||'/';
const L=ru?{copy:'Копировать',ok:'✓ Скопировано',sr:'Поиск по документации…',scm:'Искать в SCM-командах:',flt:'Фильтр разделов…',all:'Развернуть всё',min:'Свернуть всё',hint:'↑↓ выбор · Enter открыть · Esc закрыть'}:{copy:'Copy',ok:'✓ Copied',sr:'Search the docs…',scm:'Search SCM commands for',flt:'Filter sections…',all:'Expand all',min:'Collapse all',hint:'↑↓ navigate · Enter open · Esc close'};
const bar=document.createElement('div');bar.className='bar';const up=document.createElement('button');up.className='up';up.textContent='↑';up.onclick=()=>scrollTo({top:0});document.body.append(bar,up);
const fns=[()=>{const h=document.documentElement;bar.style.transform='scaleX('+scrollY/((h.scrollHeight-innerHeight)||1)+')';up.classList.toggle('show',scrollY>600)}];
let tk=0;addEventListener('scroll',()=>{tk||(tk=requestAnimationFrame(()=>{tk=0;fns.forEach(f=>f())}))},{passive:true});
const lb=document.createElement('div');lb.className='ov lb';document.body.append(lb);lb.onclick=()=>lb.classList.remove('show');
document.addEventListener('click',e=>{const i=e.target.closest('#doc img,.shot img');if(i){lb.innerHTML='<img src="'+i.src+'" alt="">';lb.classList.add('show')}});
const doc=$('#doc'),idx=[];
if(doc){
  $$('div.highlighter-rouge',doc).forEach(b=>{const l=(b.className.match(/language-([\w-]+)/)||[])[1]||'text',h=document.createElement('div');h.className='ch';h.innerHTML='<span>'+l+'</span><button type="button">'+L.copy+'</button>';b.prepend(h);const btn=h.lastChild;btn.onclick=async()=>{await navigator.clipboard.writeText($('pre',b).innerText);btn.textContent=L.ok;setTimeout(()=>btn.textContent=L.copy,1400)}});
  $$('table',doc).forEach(t=>{const w=document.createElement('div');w.className='tw';t.replaceWith(w);w.append(t)});
  const hs=$$('h2,h3',doc),T=hs.map(h=>h.textContent.trim()),seen=new Set();
  hs.forEach((h,n)=>{if(!h.id||/^section/.test(h.id)){const s=T[n].toLowerCase().replace(/[^\p{L}\p{N}]+/gu,'-').replace(/^-|-$/g,'')||'s';let k=s,j=1;while(seen.has(k)||document.getElementById(k))k=s+'-'+j++;h.id=k}seen.add(h.id);const a=document.createElement('a');a.className='anc';a.href='#'+h.id;a.textContent='#';h.prepend(a)});
  if(location.hash){const t=document.getElementById(decodeURIComponent(location.hash.slice(1)));t&&t.scrollIntoView()}
  const side=$('#side'),G=[];
  hs.forEach((h,i)=>{const o={id:h.id,t:esc(T[i]),k:[]};if(h.tagName==='H2')G.push(o);else if(G.length)G[G.length-1].k.push(o)});
  const A=o=>'<a href="#'+o.id+'" data-id="'+o.id+'">'+o.t+'</a>';
  side.innerHTML='<div class="sh"><div class="fw"><input class="f" placeholder="'+L.flt+'"></div><div class="tl"><button>'+L.all+'</button><button>'+L.min+'</button></div></div>'+G.map((g,n)=>'<div class="g shut"><div class="gh"><i>'+String(n+1).padStart(2,'0')+'</i>'+A(g)+(g.k.length?'<button class="cv" aria-label="toggle"></button>':'')+'</div>'+(g.k.length?'<div class="subw"><div class="sub"><div>'+g.k.map(A).join('')+'</div></div></div>':'')+'</div>').join('');
  const GS=$$('.g',side),links=new Map($$('a[data-id]',side).map(a=>[a.dataset.id,a])),fi=$('.f',side);
  $$('.tl button',side).forEach((b,i)=>b.onclick=()=>GS.forEach(g=>{g.classList.toggle('shut',!!i);g.dataset.pin=i?'':'1'}));
  let pos=[],lock=0,lt,act='';
  const measure=()=>{pos=hs.map(h=>h.getBoundingClientRect().top+scrollY)};
  const reveal=a=>{if(side.matches(':hover'))return;setTimeout(()=>{const r=a.getBoundingClientRect(),s=side.getBoundingClientRect();if(r.top<s.top+90||r.bottom>s.bottom-30)side.scrollTo({top:side.scrollTop+r.top-s.top-150,behavior:'smooth'})},240)};
  const setActive=id=>{if(id===act)return;act=id;$$('a.on',side).forEach(x=>x.classList.remove('on'));const a=links.get(id);if(!a)return;a.classList.add('on');const ag=a.closest('.g');GS.forEach(g=>{g.classList.toggle('cur',g===ag);if(g===ag)g.classList.remove('shut');else if(!fi.value&&!g.dataset.pin)g.classList.add('shut')});reveal(a)};
  const spy=()=>{if(lock)return;const y=scrollY+110,end=innerHeight+scrollY>=document.documentElement.scrollHeight-4;let lo=0,hi=pos.length-1,i=end?hi:0;if(!end)while(lo<=hi){const m=(lo+hi)>>1;if(pos[m]<=y){i=m;lo=m+1}else hi=m-1}hs[i]&&setActive(hs[i].id)};
  const release=()=>{lock=0;clearTimeout(lt);measure();spy()};
  const hold=()=>{lock=1;clearTimeout(lt);lt=setTimeout(release,1000)};
  addEventListener('scrollend',()=>lock&&release());
  addEventListener('hashchange',()=>{const id=decodeURIComponent(location.hash.slice(1));if(links.has(id)){hold();setActive(id)}});
  addEventListener('resize',measure);new ResizeObserver(measure).observe(doc);
  side.onclick=e=>{const c=e.target.closest('.cv');if(c){const g=c.closest('.g');g.classList.toggle('shut');g.dataset.pin=g.classList.contains('shut')?'':'1';return}const a=e.target.closest('a');if(a){hold();setActive(a.dataset.id);a.closest('.g').classList.remove('shut');document.body.classList.remove('nav')}};
  fi.oninput=e=>{const v=e.target.value.toLowerCase();GS.forEach(g=>{let any=0;$$('a',g).forEach((a,i)=>{const m=!v||a.textContent.toLowerCase().includes(v);any|=m;if(i)a.classList.toggle('hid',!m)});g.classList.toggle('hid',!any);if(v&&any)g.classList.remove('shut')});if(!v){const c=act;act='';setActive(c)}};
  fns.push(spy);measure();spy();
  let cur='',cid='';$$('h1,h2,h3,p,li,pre,td',doc).forEach(el=>{if(/^H/.test(el.tagName)){cur=el.textContent.replace(/^#/,'').trim();cid=el.id;idx.push({h:cur,t:'',id:cid,hd:1})}else if(!(el.tagName==='P'&&el.closest('li')))idx.push({h:cur,t:el.textContent.replace(/\s+/g,' '),id:cid})});
  const g=$('#bgr');g&&(g.onclick=()=>document.body.classList.toggle('nav'));
}
const ov=document.createElement('div');ov.className='ov';ov.innerHTML='<div class="pal"><input placeholder="'+L.sr+'"><ul></ul><div class="ft">'+L.hint+'</div></div>';document.body.append(ov);
const inp=$('input',ov),ul=$('ul',ov);let res=[],sel=0;
const mark=(s,ts)=>{s=esc(s);ts.forEach(t=>s=s.replace(new RegExp('('+t.replace(/[.*+?^${}()|[\]\\]/g,'\\$&')+')','ig'),'<mark>$1</mark>'));return s};
const draw=()=>{ul.innerHTML=res.map((r,i)=>'<li data-i="'+i+'"'+(i===sel?' class="sel"':'')+'><b>'+r.b+'</b><span>'+(r.s||'')+'</span></li>').join('');const s=$('.sel',ul);s&&s.scrollIntoView({block:'nearest'})};
const run=()=>{const v=inp.value.trim(),ts=v.toLowerCase().split(/\s+/).filter(Boolean);res=[];sel=0;
  if(ts.length){res=idx.map(e=>{const hh=e.h.toLowerCase(),tt=e.t.toLowerCase();if(!ts.every(t=>hh.includes(t)||tt.includes(t)))return null;return{e,k:(e.hd?3:0)+ts.filter(t=>hh.includes(t)).length}}).filter(Boolean).sort((a,b)=>b.k-a.k).slice(0,40).map(({e})=>{let s='';if(e.t){const i=Math.max(0,e.t.toLowerCase().indexOf(ts[0]));s=mark(e.t.slice(Math.max(0,i-40),i+120),ts)}return{b:mark(e.h,ts),s,id:e.id}});
    res.push({b:'⌕ '+L.scm+' “'+esc(v)+'” →',href:base+'scm/#q='+encodeURIComponent(v)})}
  draw()};
const go=r=>{if(!r)return;ov.classList.remove('show');if(r.href)location.href=r.href;else location.hash=r.id};
const openPal=()=>{if($('#q'))return $('#q').focus();ov.classList.add('show');inp.value='';run();inp.focus()};
inp.oninput=run;ov.onclick=e=>{if(e.target===ov)ov.classList.remove('show')};ul.onclick=e=>{const li=e.target.closest('li');li&&go(res[+li.dataset.i])};
$('#kb').onclick=openPal;
addEventListener('keydown',e=>{const typing=/INPUT|TEXTAREA/.test(document.activeElement.tagName);
  if((e.ctrlKey||e.metaKey)&&e.key.toLowerCase()==='k'||(e.key==='/'&&!typing)){e.preventDefault();openPal()}
  else if(e.key==='Escape'){ov.classList.remove('show');lb.classList.remove('show')}
  else if(ov.classList.contains('show')){if(e.key==='ArrowDown'){e.preventDefault();sel=Math.min(res.length-1,sel+1);draw()}else if(e.key==='ArrowUp'){e.preventDefault();sel=Math.max(0,sel-1);draw()}else if(e.key==='Enter')go(res[sel])}});
})();
