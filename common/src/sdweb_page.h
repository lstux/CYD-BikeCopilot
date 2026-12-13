// Page web du mode « Transfert » (servie par sdweb.h) : gestion de la carte SD depuis un navigateur.
// Parcourir, télécharger, supprimer, créer un dossier, envoyer des fichiers ou des dossiers entiers
// (bouton ou glisser-déposer), en sautant les fichiers déjà présents avec la même taille.
#pragma once
#include <pgmspace.h>

static const char SDWEB_PAGE[] PROGMEM = R"HTML(<!doctype html>
<html lang="fr"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>BikeCopilot · carte SD</title>
<style>
:root{--bg:#05070a;--card:#0e1319;--line:#1c242e;--txt:#f3f6f9;--sec:#8e99a6;--acc:#19d3ff;--red:#ff4d2e;--ok:#2ee66b}
*{box-sizing:border-box}body{margin:0;background:var(--bg);color:var(--txt);font:15px/1.4 system-ui,sans-serif}
header{padding:14px 16px;border-bottom:1px solid var(--line);display:flex;flex-wrap:wrap;gap:8px 16px;align-items:baseline}
h1{font-size:18px;margin:0}small,.sec{color:var(--sec)}main{max-width:900px;margin:auto;padding:12px 16px}
.bar{display:flex;flex-wrap:wrap;gap:8px;align-items:center;margin:8px 0}
button,label.btn{background:#17202a;color:var(--txt);border:1px solid var(--line);border-radius:8px;padding:7px 12px;font:inherit;cursor:pointer}
button.pri{background:var(--acc);color:#05070a;border:0;font-weight:600}button:disabled{opacity:.4}
#crumb a{color:var(--acc);text-decoration:none;cursor:pointer}
table{width:100%;border-collapse:collapse;background:var(--card);border:1px solid var(--line);border-radius:10px;overflow:hidden}
td{padding:7px 10px;border-top:1px solid var(--line)}tr:first-child td{border-top:0}
td.s{text-align:right;color:var(--sec);white-space:nowrap}td.a{text-align:right;white-space:nowrap}
a.f{color:var(--txt);text-decoration:none;cursor:pointer}a.d{color:var(--acc);font-weight:600;cursor:pointer;text-decoration:none}
.x{background:none;border:0;color:var(--sec);padding:2px 6px}.x:hover{color:var(--red)}
#drop{border:2px dashed var(--line);border-radius:10px;padding:14px;text-align:center;color:var(--sec);margin:10px 0}
#drop.on{border-color:var(--acc);color:var(--acc)}
#prog{display:none;background:var(--card);border:1px solid var(--line);border-radius:10px;padding:10px 12px;margin:10px 0}
.track{height:8px;background:#17202a;border-radius:4px;overflow:hidden;margin:6px 0}.fill{height:100%;width:0;background:var(--acc)}
#log{color:var(--red);font-size:13px;white-space:pre-wrap;max-height:8em;overflow:auto}
</style></head><body>
<header><h1>BikeCopilot · carte SD</h1><small id="info">…</small></header>
<main>
<div class="bar"><span id="crumb"></span></div>
<div class="bar">
<button id="up">⬆ Dossier parent</button>
<button id="mk">Nouveau dossier</button>
<label class="btn">Envoyer des fichiers<input id="pf" type="file" multiple hidden></label>
<label class="btn">Envoyer un dossier<input id="pd" type="file" webkitdirectory hidden></label>
<label title="Même taille = déjà là. Les tuiles font toutes 128 Ko : décocher pour remplacer des tuiles regénérées (nouveau thème)."><input id="skip" type="checkbox" checked> ignorer les fichiers déjà présents (même taille)</label>
</div>
<div id="drop">Glisse ici des fichiers ou des dossiers (ex. <b>tiles_dark</b>) : ils sont copiés dans le dossier affiché.</div>
<div id="prog"><div><b id="pt">Envoi…</b> <span class="sec" id="ps"></span></div><div class="track"><div class="fill" id="pfill"></div></div>
<div class="bar"><button id="stop">Arrêter</button></div><div id="log"></div></div>
<table id="list"></table>
</main>
<script>
const $=s=>document.querySelector(s);let cwd='/',stopReq=false,busy=false;
const fmt=n=>n<1024?n+' o':n<1048576?(n/1024).toFixed(1)+' Ko':n<1073741824?(n/1048576).toFixed(1)+' Mo':(n/1073741824).toFixed(2)+' Go';
const join=(a,b)=>(a.endsWith('/')?a:a+'/')+b;
async function info(){try{const i=await (await fetch('/api/info')).json();
$('#info').textContent=`${i.board} · firmware ${i.version} · ${fmt(i.used)} utilisés sur ${fmt(i.total)}`}catch(e){}}
async function load(p){cwd=p;const r=await fetch('/api/list?path='+encodeURIComponent(p));
if(!r.ok){$('#list').innerHTML='<tr><td>Dossier introuvable</td></tr>';return}
const l=await r.json();l.sort((a,b)=>b.d-a.d||a.n.localeCompare(b.n,'fr',{numeric:true}));
const parts=p.split('/').filter(x=>x);let acc='',h='<a data-p="/">SD</a>';
for(const x of parts){acc+='/'+x;h+=' / <a data-p="'+acc+'">'+x+'</a>'}$('#crumb').innerHTML=h;
$('#crumb').querySelectorAll('a').forEach(a=>a.onclick=()=>load(a.dataset.p));
$('#up').disabled=p=='/';
let t='';for(const e of l){const fp=join(p,e.n),q=encodeURIComponent(fp);
t+='<tr><td>'+(e.d?'<a class="d" data-p="'+fp+'">📁 '+e.n+'</a>':'<a class="f" href="/file?dl=1&path='+q+'">'+e.n+'</a>')+
'</td><td class="s">'+(e.d?'':fmt(e.s))+'</td><td class="a"><button class="x" data-del="'+fp+'" title="Supprimer">✕</button></td></tr>'}
if(!l.length)t='<tr><td class="sec">Dossier vide</td></tr>';if(l.length>=3000)t+='<tr><td class="sec">(liste limitée à 3000 éléments)</td></tr>';
$('#list').innerHTML=t;
$('#list').querySelectorAll('a.d').forEach(a=>a.onclick=()=>load(a.dataset.p));
$('#list').querySelectorAll('[data-del]').forEach(b=>b.onclick=async()=>{const x=b.dataset.del;
if(!confirm('Supprimer '+x+' ?'+(x.includes('.')?'':' (avec tout son contenu)')))return;
b.disabled=true;const r=await fetch('/api/delete?path='+encodeURIComponent(x),{method:'POST'});
if(!r.ok)alert('Suppression impossible');load(cwd);info()})}
$('#up').onclick=()=>load(cwd.replace(/\/[^/]+\/?$/,'')||'/');
$('#mk').onclick=async()=>{const n=prompt('Nom du dossier');if(!n)return;
await fetch('/api/mkdir?path='+encodeURIComponent(join(cwd,n.replace(/[\/\\]/g,'_'))),{method:'POST'});load(cwd)};
// --- envoi ---
async function stat(paths){const out=new Map();for(let i=0;i<paths.length;i+=200){const part=paths.slice(i,i+200);
const r=await fetch('/api/stat',{method:'POST',headers:{'Content-Type':'text/plain'},body:part.join('\n')});
const v=(await r.text()).split('\n');part.forEach((p,k)=>out.set(p,parseInt(v[k])))}return out}
async function send(items){if(busy||!items.length)return;busy=true;stopReq=false;
$('#prog').style.display='block';$('#log').textContent='';$('#pt').textContent='Préparation…';$('#pfill').style.width='0';
let todo=items;
if($('#skip').checked){$('#ps').textContent='vérification des fichiers déjà présents…';
const s=await stat(items.map(i=>i.path));todo=items.filter(i=>s.get(i.path)!==i.file.size)}
const total=todo.reduce((a,i)=>a+i.file.size,0),skipped=items.length-todo.length;let done=0,n=0,err=0;const t0=Date.now();
for(const it of todo){if(stopReq)break;
const fd=new FormData();fd.append('f',it.file,it.file.name);
let ok=false;for(let a=0;a<3&&!ok;a++){try{const r=await fetch('/upload?path='+encodeURIComponent(it.path),{method:'POST',body:fd});ok=r.ok}catch(e){}}
if(!ok){err++;$('#log').textContent+='échec : '+it.path+'\n'}
done+=it.file.size;n++;const sp=done/Math.max(1,(Date.now()-t0)/1000),eta=(total-done)/Math.max(1,sp);
$('#pfill').style.width=(total?100*done/total:100)+'%';
$('#pt').textContent=`${n} / ${todo.length} fichiers`;
$('#ps').textContent=`${fmt(done)} / ${fmt(total)} · ${fmt(sp)}/s · reste ${Math.ceil(eta/60)} min`+(skipped?` · ${skipped} déjà présents`:'')}
$('#pt').textContent=stopReq?'Arrêté':(err?`Terminé avec ${err} échec(s)`:'Terminé');
if(!todo.length)$('#ps').textContent=`rien à envoyer (${skipped} déjà présents)`;
busy=false;load(cwd);info()}
$('#stop').onclick=()=>stopReq=true;
const fromInput=(fl)=>[...fl].map(f=>({file:f,path:join(cwd,(f.webkitRelativePath||f.name))}));
$('#pf').onchange=e=>{send(fromInput(e.target.files));e.target.value=''};
$('#pd').onchange=e=>{send(fromInput(e.target.files));e.target.value=''};
// glisser-déposer (dossiers compris)
const dz=$('#drop');
['dragenter','dragover'].forEach(ev=>document.addEventListener(ev,e=>{e.preventDefault();dz.classList.add('on')}));
['dragleave','drop'].forEach(ev=>document.addEventListener(ev,e=>{e.preventDefault();dz.classList.remove('on')}));
function walk(entry,base,out){return new Promise(res=>{
if(entry.isFile)entry.file(f=>{out.push({file:f,path:join(cwd,base+f.name)});res()},()=>res());
else{const rd=entry.createReader(),all=[];const next=()=>rd.readEntries(async es=>{if(!es.length){
for(const e of all)await walk(e,base+entry.name+'/',out);res()}else{all.push(...es);next()}},()=>res());next()}})}
document.addEventListener('drop',async e=>{const items=[...e.dataTransfer.items].map(i=>i.webkitGetAsEntry&&i.webkitGetAsEntry()).filter(x=>x);
const out=[];$('#prog').style.display='block';$('#pt').textContent='Lecture des dossiers…';
for(const en of items)await walk(en,'',out);send(out)});
load('/');info();
</script></body></html>
)HTML";
