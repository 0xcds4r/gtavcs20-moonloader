(()=>{
const $=(s,r=document)=>r.querySelector(s),$$=(s,r=document)=>[...r.querySelectorAll(s)];
const esc=s=>String(s).replace(/[&<>"]/g,c=>({'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]));
const ru=document.documentElement.lang==='ru',base=document.body.dataset.base||'/';
const L=ru?{copy:'Копировать',ok:'✓ Скопировано',sr:'Поиск по документации…',scm:'Искать в SCM-командах:',flt:'Фильтр разделов…',all:'Развернуть всё',min:'Свернуть всё',hint:'↑↓ выбор · Enter открыть · Esc закрыть'}:{copy:'Copy',ok:'✓ Copied',sr:'Search the docs…',scm:'Search SCM commands for',flt:'Filter sections…',all:'Expand all',min:'Collapse all',hint:'↑↓ navigate · Enter open · Esc close'};
const bar=document.createElement('div');bar.className='bar';const up=document.createElement('button');up.className='up';up.textContent='↑';up.onclick=()=>scrollTo({top:0});document.body.append(bar,up);
addEventListener('scroll',()=>{const h=document.documentElement;bar.style.width=scrollY/((h.scrollHeight-innerHeight)||1)*100+'%';up.classList.toggle('show',scrollY>600)},{passive:true});
const lb=document.createElement('div');lb.className='ov lb';document.body.append(lb);lb.onclick=()=>lb.classList.remove('show');
document.addEventListener('click',e=>{const i=e.target.closest('#doc img,.shot img');if(i){lb.innerHTML='<img src="'+i.src+'" alt="">';lb.classList.add('show')}});
const doc=$('#doc'),idx=[];
if(doc){
  $$('pre',doc).forEach(p=>{let b=p.closest('div.highlighter-rouge');if(!b){b=document.createElement('div');b.className='highlighter-rouge';p.replaceWith(b);b.append(p)}if($('.ch',b))return;const l=((b.className+' '+(p.firstElementChild?p.firstElementChild.className:'')).match(/language-([\w-]+)/)||[])[1]||'text',h=document.createElement('div');h.className='ch';h.innerHTML='<span>'+l+'</span><button type="button">'+L.copy+'</button>';b.prepend(h);const btn=h.lastChild;btn.onclick=async()=>{await navigator.clipboard.writeText(p.innerText);btn.textContent=L.ok;setTimeout(()=>btn.textContent=L.copy,1400)}});
  $$('table',doc).forEach(t=>{const w=document.createElement('div');w.className='tw';t.replaceWith(w);w.append(t)});
  const hs=$$('h2,h3',doc),T=hs.map(h=>h.textContent.trim()),seen=new Set();
  hs.forEach(h=>{if(!h.id||/^section/.test(h.id)){const s=T[hs.indexOf(h)].toLowerCase().replace(/[^\p{L}\p{N}]+/gu,'-').replace(/^-|-$/g,'')||'s';let n=s,k=1;while(seen.has(n)||document.getElementById(n))n=s+'-'+k++;h.id=n}seen.add(h.id);const a=document.createElement('a');a.className='anc';a.href='#'+h.id;a.textContent='#';h.prepend(a)});
  if(location.hash){const t=document.getElementById(decodeURIComponent(location.hash.slice(1)));t&&t.scrollIntoView()}
  const side=$('#side'),G=[];
  hs.forEach((h,i)=>{const o={id:h.id,t:esc(T[i]),k:[]};if(h.tagName==='H2')G.push(o);else if(G.length)G[G.length-1].k.push(o)});
  const A=o=>'<a href="#'+o.id+'" data-id="'+o.id+'">'+o.t+'</a>';
  const tree=G.map((g,n)=>'<div class="g shut"><div class="gh"><i>'+String(n+1).padStart(2,'0')+'</i>'+A(g)+(g.k.length?'<button class="cv" aria-label="toggle"></button>':'')+'</div>'+(g.k.length?'<div class="sub">'+g.k.map(A).join('')+'</div>':'')+'</div>').join('');
  side.innerHTML='<input class="f" placeholder="'+L.flt+'"><div class="tl"><button>'+L.all+'</button><button>'+L.min+'</button></div>'+tree;
  const gs=()=>$$('.g',side);$$('.tl button',side).forEach((b,i)=>b.onclick=()=>gs().forEach(g=>{g.classList.toggle('shut',!!i);g.dataset.pin=i?'':'1'}));
  side.onclick=e=>{const c=e.target.closest('.cv');if(c){const g=c.closest('.g');g.classList.toggle('shut');g.dataset.pin=g.classList.contains('shut')?'':'1';return}const a=e.target.closest('a');if(a){a.closest('.g').classList.remove('shut');document.body.classList.remove('nav')}};
  $('.f',side).oninput=e=>{const v=e.target.value.toLowerCase();gs().forEach(g=>{let any=0;$$('a',g).forEach((a,i)=>{const m=!v||a.textContent.toLowerCase().includes(v);any|=m;if(i)a.classList.toggle('hid',!m)});g.classList.toggle('hid',!any);if(v&&any)g.classList.remove('shut')})};
  const io=new IntersectionObserver(es=>es.forEach(en=>{if(!en.isIntersecting)return;$$('a.on',side).forEach(x=>x.classList.remove('on'));const a=$('a[data-id="'+en.target.id+'"]',side);if(!a)return;a.classList.add('on');const ag=a.closest('.g'),fl=$('.f',side).value;gs().forEach(g=>{g.classList.toggle('cur',g===ag);if(g===ag)g.classList.remove('shut');else if(!fl&&!g.dataset.pin)g.classList.add('shut')});const r=a.getBoundingClientRect(),s=side.getBoundingClientRect();if(r.top<s.top+60||r.bottom>s.bottom-20)side.scrollTop+=r.top-s.top-140}),{rootMargin:'-70px 0px -78% 0px'});
  hs.forEach(h=>io.observe(h));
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
const go=r=>{if(!r)return;ov.classList.remove('show');if(r.href)location.href=r.href;else{location.hash=r.id}};
const openPal=()=>{if($('#q'))return $('#q').focus();ov.classList.add('show');inp.value='';run();inp.focus()};
inp.oninput=run;ov.onclick=e=>{if(e.target===ov)ov.classList.remove('show')};ul.onclick=e=>{const li=e.target.closest('li');li&&go(res[+li.dataset.i])};
$('#kb').onclick=openPal;
addEventListener('keydown',e=>{const t=document.activeElement.tagName,typing=/INPUT|TEXTAREA/.test(t);
  if((e.ctrlKey||e.metaKey)&&e.key.toLowerCase()==='k'||(e.key==='/'&&!typing)){e.preventDefault();openPal()}
  else if(e.key==='Escape'){ov.classList.remove('show');lb.classList.remove('show')}
  else if(ov.classList.contains('show')){if(e.key==='ArrowDown'){e.preventDefault();sel=Math.min(res.length-1,sel+1);draw()}else if(e.key==='ArrowUp'){e.preventDefault();sel=Math.max(0,sel-1);draw()}else if(e.key==='Enter')go(res[sel])}});
})();
