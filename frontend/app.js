const $ = (s, r = document) => r.querySelector(s);
const esc = s => String(s).replace(/[&<>"']/g, c => ({
    '&': '&amp;',
    '<': '&lt;',
    '>': '&gt;',
    '"': '&quot;',
    "'": '&#39;'
} [c]));
const palette = ['#347a91', '#976849', '#7276a3', '#3b8370', '#a05d72', '#737e43'];
const color = p => p < 0 ? '#849197' : palette[(p - 101) % palette.length];
const paths = {
    Inspector: 'M4 5h16v14H4z M8 15v-3m4 3V9m4 6V7',
    Calculator: 'M6 3h12v18H6z M9 6h6 M9 10h1m4 0h1m-6 4h1m4 0h1m-6 4h1m4 0h1',
    Editor: 'M5 3h14v18H5z M8 7h8M8 11h8M8 15h5',
    Terminal: 'M3 5h18v14H3z M6 9l3 3-3 3m6 0h5',
    Files: 'M3 7V5h7l2 3h9v12H3z',
    Guide: 'M12 3a9 9 0 1 0 0 18 9 9 0 0 0 0-18 M9.5 9a2.5 2.5 0 1 1 4.4 1.6c-1.4 1.3-1.9 1.5-1.9 3.4 M12 17.5v.1'
};
const icon = (key, size = 21) => `<svg width="${size}" height="${size}" viewBox="0 0 24 24" fill="none" stroke="currentColor" stroke-width="1.5" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="${paths[key]}"/></svg>`;
const apps = {
    Inspector: {
        name: 'Kernel Inspector'
    },
    Calculator: {
        name: 'Calculator',
        burst: 4
    },
    Editor: {
        name: 'Text Editor',
        burst: 1000
    },
    Terminal: {
        name: 'Terminal',
        burst: 6
    },
    Files: {
        name: 'File Explorer'
    },
    Guide: {
        name: 'OScope Guide'
    }
};
let state, playing = false,
    timer = null,
    chain = Promise.resolve(),
    z = 10,
    serial = 0,
    selectedPid = null;
let labKind='rw', labPlaying=false, labTimer=null, labState=null, labChain=Promise.resolve();
let fileLockState=null, guideReady=false, guideChain=Promise.resolve();
let fsPath = '/', fsBack = [], fsForward = [], fsListing = null, fsSelection = null, fsSelectionParent = '/', fsDisplayed = [];
const windows = new Map();

function toast(message) {
    const t = $('#toast');
    t.textContent = message;
    t.style.display = 'block';
    clearTimeout(t.hide);
    t.hide = setTimeout(() => t.style.display = 'none', 5000);
}

function api(path, body) {
    const op = chain.then(async () => {
        const response = await fetch('/api/' + path, body === undefined ? {} : {
            method: 'POST',
            headers: {
                'Content-Type': 'application/json'
            },
            body: JSON.stringify(body)
        });
        const data = await response.json();
        if (!response.ok) throw Error(data.error || `HTTP ${response.status}`);
        state = data;
        $('#connection').textContent = 'Engine connected';
        render();
        return data;
    });
    chain = op.catch(() => {});
    return op;
}

function action(fn) {
    return async (...args) => {
        try {
            await fn(...args);
        } catch (e) {
            toast(e.message);
        }
    };
}

function pause() {
    playing = false;
    clearTimeout(timer);
    timer = null;
    render();
    return chain;
}

function schedule() {
    if (!playing || timer) return;
    const speed = Number($('#speed')?.value || 700);
    timer = setTimeout(async () => {
        timer = null;
        if (!playing) return;
        try {
            await api('tick', {});
        } catch (e) {
            pause();
            toast(e.message);
            return;
        }
        schedule();
    }, speed);
}

function clamp(w) {
    const d = $('#desktop');
    w.style.width = Math.min(parseFloat(w.style.width) || w.offsetWidth, d.clientWidth) + 'px';
    w.style.height = Math.min(parseFloat(w.style.height) || w.offsetHeight, d.clientHeight) + 'px';
    w.style.left = Math.max(0, Math.min(parseFloat(w.style.left) || 0, d.clientWidth - w.offsetWidth)) + 'px';
    w.style.top = Math.max(0, Math.min(parseFloat(w.style.top) || 0, d.clientHeight - w.offsetHeight)) + 'px';
}

function focus(w) {
    document.querySelectorAll('.window').forEach(x => x.classList.remove('focused'));
    w.classList.add('focused');
    w.style.zIndex = ++z;
}

function taskList() {
    const t = $('#tasks');
    t.replaceChildren();
    for (const [id, record] of windows) {
        const b = document.createElement('button');
        b.innerHTML = icon(record.key, 15) + ' ' + esc(apps[record.key].name);
        b.title = 'Restore ' + apps[record.key].name;
        b.onclick = () => {
            record.el.hidden = false;
            record.el.style.display = 'flex';
            focus(record.el);
        };
        t.append(b);
    }
}
async function openApp(key, file=null) {
    if (key === 'Inspector' || key === 'Guide') {
        const old = [...windows.values()].find(w => w.key === key);
        if (old) {
            old.el.style.display = 'flex';
            focus(old.el);
            return;
        }
    }
    let pid = null;
    if (apps[key].burst) {
        const data = await api('processes', {
            name: key==='Editor'&&file?`Text Editor: ${file.name}`:apps[key].name,
            burst: apps[key].burst
        });
        pid = data.processes.at(-1).pid;
    }
    const id = ++serial,
        w = document.createElement('section');
    w.className = 'window ' + (key === 'Inspector' ? 'inspector' : '');
    w.setAttribute('aria-label', apps[key].name);
    w.dataset.app = key;
    const isInspector = key === 'Inspector';
    const isGuide=key==='Guide';
    w.style.width = (isInspector ? 1080 : isGuide ? 970 : key === 'Calculator' ? 310 : 560) + 'px';
    w.style.height = (isInspector ? 630 : isGuide ? 650 : key === 'Calculator' ? 424 : 390) + 'px';
    w.style.left = (isInspector ? 130 : 200 + (id % 5) * 35) + 'px';
    w.style.top = (isInspector ? 18 : 55 + (id % 5) * 22) + 'px';
    const windowTitle=key==='Editor'&&file?`Text Editor — ${file.name}`:apps[key].name;
    w.innerHTML = `<div class="titlebar">${icon(key,17)}<strong>${esc(windowTitle)}</strong><div class="window-controls"><button title="Minimize" aria-label="Minimize">−</button><button title="Maximize" aria-label="Maximize">□</button><button class="close" title="Close" aria-label="Close">×</button></div></div><div class="window-body"></div><div class="workload"></div>`;
    $('#desktop').append(w);
    windows.set(id, {
        el: w,
        key,
        pid,
        file:key==='Editor'?{name:file?.name||'',path:file?.path||''}:null,
        draft:'',
        draftDirty:false,
        draftRevision:0,
        generation: state?.generation
    });
    clamp(w);
    focus(w);
    taskList();
    w.addEventListener('pointerdown', () => focus(w));
    const controls = $('.window-controls', w).children;
    controls[0].onclick = () => w.style.display = 'none';
    let previous = null;
    controls[1].onclick = () => {
        if (previous) {
            Object.assign(w.style, previous);
            previous = null;
            clamp(w);
        } else {
            previous = {
                left: w.style.left,
                top: w.style.top,
                width: w.style.width,
                height: w.style.height
            };
            Object.assign(w.style, {
                left: '0px',
                top: '0px',
                width: $('#desktop').clientWidth + 'px',
                height: $('#desktop').clientHeight + 'px'
            });
        }
    };
    controls[2].onclick = action(async () => {
        const r = windows.get(id);
        const p = state?.processes.find(p => p.pid === pid);
        if (r.generation === state.generation && p && p.state !== 'TERMINATED') await api('kill', {
            pid
        });
        w.remove();
        windows.delete(id);
        taskList();
        if (r.key === 'Editor' && guideReady) await refreshGuide();
        if (r.key === 'Editor' && [...windows.values()].some(x => x.key === 'Files'))
            await loadExplorer(fsPath, false);
    });
    const title = $('.titlebar', w);
    let drag;
    title.addEventListener('pointerdown', e => {
        if (e.target.closest('button') || previous) return;
        drag = {
            x: e.clientX,
            y: e.clientY,
            left: w.offsetLeft,
            top: w.offsetTop
        };
        title.setPointerCapture(e.pointerId);
    });
    title.addEventListener('pointermove', e => {
        if (!drag) return;
        w.style.left = drag.left + e.clientX - drag.x + 'px';
        w.style.top = drag.top + e.clientY - drag.y + 'px';
        clamp(w);
    });
    title.addEventListener('pointerup', () => drag = null);
    title.addEventListener('pointercancel', () => drag = null);
    const body = $('.window-body', w);
    if (isInspector) buildInspector(body);
    else if (isGuide) await buildGuide(body);
    else if (key === 'Calculator') buildCalculator(body);
    else if (key === 'Editor') {
        await buildSharedEditor(body, pid, file);
        if (guideReady) await refreshGuide();
    } else if (key === 'Terminal') buildTerminal(body);
    else buildExplorer(body);
    render();
}

async function fileLockRequest(route,data={}) {
    const operation=guideChain.then(async()=>{const response=await fetch('/api/file-lock/'+route,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(data)});const result=await response.json();if(!response.ok)throw Error(result.error||'File access request failed');return result;});
    guideChain=operation.catch(()=>{});return operation;
}
async function guideReset(policy='reader_preference'){fileLockState=await fileLockRequest('reset',{policy});return fileLockState;}
async function refreshGuide(){
    fileLockState=await fileLockRequest('state');
    const root=$('.guide-window');if(root)drawGuide(root);
    await Promise.all([...windows.values()].filter(r=>r.key==='Editor').map(r=>updateEditor(r.el,r.pid,r.file)));
}
async function buildGuide(body){
    body.innerHTML='<div class="guide-window"><div class="guide-top"><div><div class="eyebrow">OSCOPE / INTERACTIVE WALKTHROUGH</div><h2>Readers–Writers: your files</h2><p>Create or open text files in File Explorer. Each Editor is a real process requesting access to its selected file.</p></div><button class="primary" data-guide="reset">Reset lock experiment</button></div><section class="guide-step"></section><section class="guide-controls"><label>Scheduling policy <select data-guide-policy><option value="reader_preference">Reader preference</option><option value="writer_preference">Writer preference</option></select></label><button data-guide="apply-policy">Apply policy and clear requests</button></section><div class="guide-layout"><section class="guide-monitor"><header><b>FILE LOCK MONITOR</b><span>locks follow each file and Editor PID</span></header><div class="guide-resource"></div><div class="guide-graph-wrap"><div class="guide-subhead">RESOURCE-ALLOCATION GRAPH <span>file ↔ Editor process</span></div><div class="guide-graph"></div><div class="guide-legend"><span><i class="allocation"></i>file grants access to process</span><span><i class="request"></i>process waits for file</span></div></div><div class="guide-subhead guide-participants-head">OPEN EDITOR PROCESSES</div><div class="guide-actors"></div></section><section class="guide-events"><header>RECENT LOCK EVENTS</header><div></div></section></div><div class="guide-footer">Open two or more Editors on the same file to see contention. Editors on different files do not block one another.</div></div>';
    body.closest('.window').classList.add('guide-window-host');
    body.onclick=action(async e=>{
        if(e.target.closest('[data-guide="reset"]')){await guideReset($('[data-guide-policy]',body).value);await refreshGuide();return;}
        if(e.target.closest('[data-guide="editor"]')){await openApp('Editor',{name:'Shared Notes.txt',path:'/Shared Notes.txt'});return;}
        if(e.target.closest('[data-guide="editor-twice"]')){for(let i=0;i<2;i++)await openApp('Editor',{name:'Shared Notes.txt',path:'/Shared Notes.txt'});return;}
        if(e.target.closest('[data-guide="editor-four"]')){for(let i=0;i<4;i++)await openApp('Editor',{name:'Shared Notes.txt',path:'/Shared Notes.txt'});return;}
        if(e.target.closest('[data-guide="files"]')){await openApp('Files');return;}
        if(e.target.closest('[data-guide="apply-policy"]')){await guideReset($('[data-guide-policy]',body).value);await refreshGuide();toast('Policy applied; active file requests were cleared');return;}
        const button=e.target.closest('[data-guide-pid]');if(!button)return;
        const pid=Number(button.dataset.guidePid),op=button.dataset.guideOp,record=[...windows.values()].find(r=>r.key==='Editor'&&r.pid===pid);
        if(op==='focus'){if(record){record.el.style.display='flex';focus(record.el);}return;}
        if(op==='release')await fileLockRequest('release',{pid});
        else if(record?.file?.path)await fileLockRequest('request',{pid,path:record.file.path,role:op});
        else throw Error('This Editor has no file open');
        await api('state');await refreshGuide();
    });
    if(!guideReady){fileLockState=await fileLockRequest('state');guideReady=true;}
    await refreshGuide();
}
function drawGuide(body){
    const root=body.matches('.guide-window')?body:$('.guide-window',body);if(!root||!fileLockState)return;
    const editors=[...windows.values()].filter(r=>r.key==='Editor'&&r.pid),actors=fileLockState.actors||[],procByPid=new Map((state?.processes||[]).map(p=>[p.pid,p]));
    const active=actors.filter(a=>a.state==='READING'||a.state==='WRITING'),waiting=actors.filter(a=>a.state==='WAITING');
    let headline='Open a text file in one or more Editor windows to begin.',detail='Choose read mode for shared access or write mode for exclusive access. Open the same file in another Editor to test the lock.';
    if(waiting.length){headline=`${waiting.length} Editor process${waiting.length===1?' is':'es are'} waiting for file access.`;detail='Release the active lock on the matching file. A waiting Editor gets access when the owner or readers release it.';}
    else if(active.length){headline=`${active.length} Editor process${active.length===1?' has':'es have'} active file access.`;detail='Readers can share one file. A writer holds exclusive access. Editors on other files remain independent.';}
    $('.guide-step',root).innerHTML=`<div class="guide-step-number">CURRENT STATE</div><h3>${esc(headline)}</h3><p>${esc(detail)}</p><div class="guide-step-actions"><button data-guide="files">Open File Explorer</button><button data-guide="editor">Open Shared Notes.txt</button><button data-guide="editor-twice">Open two Editors on same file</button><button data-guide="editor-four">Open four Editors on same file</button></div>`;
    const policy=$('[data-guide-policy]',root);if(policy&&document.activeElement!==policy)policy.value=fileLockState.policy;
    const resources=new Map();for(const path of fileLockState.resources||[])resources.set(path,path.split('/').filter(Boolean).at(-1)||'/');for(const r of editors)if(r.file?.path)resources.set(r.file.path,r.file.name);
    const files=[...resources.entries()].sort((a,b)=>a[0].localeCompare(b[0]));
    $('.guide-resource',root).innerHTML=`<div class="guide-semaphores"><span>Open Editors <b>${editors.length}</b></span><span>Active locks <b>${active.length}</b></span><span>Waiting <b>${waiting.length}</b></span><span>Policy <b>${fileLockState.policy==='writer_preference'?'writer preference':'reader preference'}</b></span></div>`;
    const cards=editors.map(r=>{const actor=actors.find(a=>a.pid===r.pid),proc=procByPid.get(r.pid),status=actor?.state||'IDLE';return {r,actor,proc,status,canRequest:!!r.file?.path&&status==='IDLE'&&proc?.state!=='TERMINATED'};});
    $('.guide-actors',root).innerHTML=cards.length?cards.map(a=>`<article class="guide-actor ${a.status.toLowerCase()}"><div class="guide-actor-title"><b>P${a.r.pid}</b><span>${esc(a.status)}</span></div><small>${esc(a.r.file?.name||'No file selected')} · ${a.proc?`CPU ${a.proc.state}`:'process ended'}</small><div class="guide-actor-actions"><button data-guide-op="focus" data-guide-pid="${a.r.pid}">Focus</button><button data-guide-op="reader" data-guide-pid="${a.r.pid}" ${a.canRequest?'':'disabled'}>Read</button><button data-guide-op="writer" data-guide-pid="${a.r.pid}" ${a.canRequest?'':'disabled'}>Write</button><button data-guide-op="release" data-guide-pid="${a.r.pid}" ${a.actor?'':'disabled'}>Release</button></div></article>`).join(''):'<div class="guide-empty">Open a file in Text Editor; its process appears here.</div>';
    const processY=new Map(cards.map((a,i)=>[a.r.pid,35+i*64])),resourceY=new Map(files.map((f,i)=>[f[0],35+i*86])),height=Math.max(180,cards.length*64+50,files.length*86+50),edges=[];
    for(const actor of actors){const py=processY.get(actor.pid),ry=resourceY.get(actor.path);if(py===undefined||ry===undefined)continue;if(actor.state==='READING'||actor.state==='WRITING')edges.push(`<path class="graph-edge allocation" d="M340 ${ry} C245 ${ry}, 210 ${py}, 112 ${py}" marker-end="url(#graph-arrow-allocation)"/><text class="graph-label" x="220" y="${Math.max(12,Math.min(height-8,(ry+py)/2))}">${actor.state==='READING'?'read':'write'}</text>`);else if(actor.state==='WAITING')edges.push(`<path class="graph-edge request" d="M112 ${py} C210 ${py}, 245 ${ry}, 340 ${ry}" marker-end="url(#graph-arrow-request)"/><text class="graph-label" x="220" y="${Math.max(12,Math.min(height-8,(ry+py)/2))}">wait</text>`);}
    const processNodes=cards.map(a=>`<g class="graph-process ${a.status.toLowerCase()}" transform="translate(70 ${processY.get(a.r.pid)})"><circle r="28"/><text class="graph-pid" y="-2">P${a.r.pid}</text><text class="graph-status" y="12">${esc(a.status)}</text></g>`).join('');
    const fileNodes=files.map(([path,name])=>`<g class="graph-resource" transform="translate(340 ${resourceY.get(path)})"><rect x="0" y="-30" width="126" height="60" rx="8"/><text x="63" y="-2">${esc(name.length>20?name.slice(0,18)+'…':name)}</text><text class="graph-capacity" x="63" y="14">shared readers / one writer</text></g>`).join('');
    $('.guide-graph',root).innerHTML=`<svg viewBox="0 0 475 ${height}" role="img" aria-label="Resource allocation graph for files and Text Editor processes"><defs><marker id="graph-arrow-allocation" markerWidth="8" markerHeight="8" refX="7" refY="4" orient="auto"><path d="M0 0L8 4L0 8z"/></marker><marker id="graph-arrow-request" markerWidth="8" markerHeight="8" refX="7" refY="4" orient="auto"><path d="M0 0L8 4L0 8z"/></marker></defs>${edges.join('')}${fileNodes}${processNodes}</svg>`;
    const events=fileLockState.events||[];$('.guide-events div',root).innerHTML=events.slice(-14).reverse().map(x=>`<div><time>t=${x.time}</time><span><b>${esc(x.kind)}</b> ${esc(x.message)}</span></div>`).join('')||'<p>No file lock events yet.</p>';
}
async function buildSharedEditor(body,pid,file){
    const selected=file||{};
    body.innerHTML=`<div class="editor-access"><strong>${esc(selected.name||'Untitled document')}</strong>${selected.path?'<button data-editor-request="reader">Open in read mode</button><button data-editor-request="writer">Open in write mode</button><button data-editor-save disabled>Save</button><button data-editor-release disabled>Release access</button>':'<button data-editor-explorer>Open or create a file</button>'}<small>${selected.path?'':'No file is open. Choose an existing file or create one in File Explorer.'}</small></div><textarea class="editor" aria-label="${esc(selected.name||'Untitled document')}" placeholder="Your document is empty." spellcheck="false" readonly></textarea>`;
    const root=body;
    root.onclick=action(async e=>{
        if(e.target.closest('[data-editor-explorer]')){await openApp('Files');return;}
        const req=e.target.closest('[data-editor-request]');
        if(req){if(!selected.path)throw Error('Choose a file in File Explorer first');await fileLockRequest('request',{role:req.dataset.editorRequest,pid,path:selected.path});await api('state');await refreshGuide();return;}
        if(e.target.closest('[data-editor-release]')){await fileLockRequest('release',{pid});await api('state');await refreshGuide();return;}
        if(e.target.closest('[data-editor-save]')){if(activeRole(pid)!=='writer')throw Error('Request write mode before saving');const parent=selected.path.slice(0,selected.path.lastIndexOf('/'))||'/',name=selected.path.slice(selected.path.lastIndexOf('/')+1),record=[...windows.values()].find(r=>r.pid===pid&&r.key==='Editor'),content=$('.editor',root).value;await fsRequest('save',{path:parent,name,content});if(record){record.draft=content;record.draftDirty=false;record.draftRevision++;}await refreshGuide();toast(`${name} saved`);}
    });
    const record=[...windows.values()].find(r=>r.pid===pid&&r.key==='Editor'),area=$('.editor',root);
    area.addEventListener('input',()=>{if(!record)return;record.draft=area.value;record.draftDirty=true;record.draftRevision++;});
    await updateEditor(root.closest('.window'),pid,selected);
}
function activeRole(pid){const actor=fileLockState?.actors.find(a=>a.pid===pid);if(actor?.state==='READING')return'reader';if(actor?.state==='WRITING')return'writer';return null;}
async function updateEditor(win,pid,file){
    if(!win||!pid||!file?.path)return;
    const area=$('.editor',win),status=$('.editor-access small',win),record=[...windows.values()].find(r=>r.el===win&&r.pid===pid);
    if(!area)return;
    const revision=record?.draftRevision||0;
    try{
        const parent=file.path.slice(0,file.path.lastIndexOf('/'))||'/',name=file.path.slice(file.path.lastIndexOf('/')+1);
        const listing=await fsRequest('list',{path:parent}),entry=listing.entries.find(x=>x.name===name);
        if(!entry)throw Error('This file no longer exists in the virtual file system');
        if(record?.draftDirty)area.value=record.draft;
        else if((record?.draftRevision||0)===revision){area.value=entry.content||'';if(record)record.draft=area.value;}
        const actor=fileLockState?.actors.find(a=>a.pid===pid),role=activeRole(pid),waiting=actor?.state==='WAITING';
        status.textContent=role?`${role} access active ? PID ${pid}`:waiting?`Waiting for ${actor.role} access ? PID ${pid}`:`PID ${pid} ? choose read or write mode`;
        area.readOnly=role!=='writer';
        $('.editor-access [data-editor-save]',win).disabled=role!=='writer';
        $('.editor-access [data-editor-release]',win).disabled=!actor;
        $('.editor-access [data-editor-request="reader"]',win).disabled=!!actor;
        $('.editor-access [data-editor-request="writer"]',win).disabled=!!actor;
    }catch(e){status.textContent=e.message;area.readOnly=true;}
}

async function labRequest(route, data={}) {
    const operation=labChain.then(async()=>{const response=await fetch('/api/concurrency/'+route,{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(data)});const result=await response.json();if(!response.ok)throw Error(result.error||'Concurrency simulation failed');return result;});
    labChain=operation.catch(()=>{});return operation;
}
function labRoute(){return labKind==='rw'?'rw':'dp';}
function labHighlight(line){return esc(line).replace(/\b(void|int|if|else|for|return|static|while)\b/g,'<span class="code-keyword">$1</span>').replace(/(\/\/.*)$/,'<span class="code-comment">$1</span>');}
async function refreshLab(){labState=await labRequest(`${labRoute()}/state`);drawLab();}
async function stepLab(){labState=await labRequest(`${labRoute()}/step`);drawLab();}
function buildConcurrencyLab(body){
    body.innerHTML=`<div class="concurrency-lab"><div class="lab-heading"><div><div class="eyebrow">KERNEL / SYNCHRONIZATION</div><h2>Concurrency Lab</h2></div><span class="head-note">Deterministic C simulation · manual or automatic ticks</span></div><div class="lab-controls"><button class="primary" data-lab="play">Play</button><button data-lab="step">Step +1</button><button data-lab="reset">Reset</button><label>Speed <select id="lab-speed"><option value="1200">Slow</option><option value="700" selected>Normal</option><option value="250">Fast</option></select></label><span class="lab-clock"></span></div><nav class="lab-tabs"><button data-kind="rw" class="active">Readers–Writers</button><button data-kind="dp">Dining Philosophers</button></nav><div class="lab-strategy"></div><div class="lab-main"><section class="lab-visual"></section><aside class="lab-code"><header><span>▣</span> synchronization.c <b>C</b></header><pre></pre></aside></div><section class="lab-events"><h3>EVENT LOG</h3><div></div></section></div>`;
    const root=$('.concurrency-lab',body);
    root.onclick=action(async e=>{
        const tab=e.target.closest('[data-kind]');if(tab){labKind=tab.dataset.kind;labPlaying=false;clearTimeout(labTimer);root.querySelectorAll('.lab-tabs button').forEach(b=>b.classList.toggle('active',b===tab));await refreshLab();return;}
        const actionName=e.target.closest('[data-lab]')?.dataset.lab;if(actionName==='play'){labPlaying=!labPlaying;drawLab();if(labPlaying)runLab();return;}if(actionName==='step'){labPlaying=false;clearTimeout(labTimer);await stepLab();return;}if(actionName==='reset'){labPlaying=false;clearTimeout(labTimer);await resetLab();return;}
        const participant=e.target.closest('[data-rw-stop]');if(participant){await labRequest('rw/stop',{role:participant.dataset.role,id:Number(participant.dataset.rwStop)});await refreshLab();return;}
        const role=e.target.closest('[data-role]')?.dataset.role;if(role){await labRequest('rw/start',{role});await refreshLab();return;}
        if(e.target.closest('[data-dp-all]')){await labRequest('dp/start',{all:true});await refreshLab();return;}
        const philosopher=e.target.closest('[data-philosopher]');if(philosopher){const id=Number(philosopher.dataset.philosopher),p=labState.philosophers[id];await labRequest(p.state==='THINKING'?'dp/start':'dp/stop',{id});await refreshLab();}
    });
    $('.lab-strategy',root).onchange=action(async e=>{if(!e.target.matches('select'))return;labPlaying=false;clearTimeout(labTimer);await resetLab(e.target.value);});
    refreshLab().catch(e=>toast(e.message));
}
async function resetLab(value){const strategy=value||$('.lab-strategy select')?.value|| (labKind==='rw'?'reader_preference':'naive');labState=await labRequest(`${labRoute()}/reset`,{policy:strategy,strategy});drawLab();}
async function runLab(){if(!labPlaying)return;try{await stepLab();}catch(e){labPlaying=false;toast(e.message);drawLab();return;}labTimer=setTimeout(runLab,Number($('#lab-speed')?.value||700));}
function drawLab(){
    const root=$('.concurrency-lab');if(!root||!labState)return;
    $('.lab-clock',root).textContent=`tick ${labState.clock}`;root.querySelector('[data-lab="play"]').textContent=labPlaying?'Pause':'Play';
    root.querySelectorAll('.lab-tabs button').forEach(b=>b.classList.toggle('active',b.dataset.kind===labKind));
    const strategy=labKind==='rw'?labState.policy:labState.strategy;
    $('.lab-strategy',root).innerHTML=labKind==='rw'?`<label>Policy <select><option value="reader_preference" ${strategy==='reader_preference'?'selected':''}>Reader preference</option><option value="writer_preference" ${strategy==='writer_preference'?'selected':''}>Writer preference</option></select></label><small>Reader preference may starve writers; writer preference blocks new readers while writers wait.</small>`:`<label>Strategy <select><option value="naive" ${strategy==='naive'?'selected':''}>Naive · can deadlock</option><option value="resource_order" ${strategy==='resource_order'?'selected':''}>Resource ordering · prevents cycles</option></select></label><small>Resource ordering always acquires the lower-numbered fork first.</small>`;
    if(labKind==='rw'){
        const readers=labState.readers.map(p=>`<div class="participant ${p.state.toLowerCase()}"><b>R${p.id}</b><span>${p.state}</span><small>${p.state==='READING'?`${p.remaining} ticks in read section`:''}</small>${!['DONE','STOPPED'].includes(p.state)?`<button data-rw-stop="${p.id}" data-role="reader" title="Stop reader">×</button>`:''}</div>`).join('')||'<p class="lab-empty">No readers yet.</p>';
        const writers=labState.writers.map(p=>`<div class="participant ${p.state.toLowerCase()}"><b>W${p.id}</b><span>${p.state}</span><small>${p.state==='WRITING'?`${p.remaining} ticks in write section`:''}</small>${!['DONE','STOPPED'].includes(p.state)?`<button data-rw-stop="${p.id}" data-role="writer" title="Stop writer">×</button>`:''}</div>`).join('')||'<p class="lab-empty">No writers yet.</p>';
        $('.lab-visual',root).innerHTML=`<div class="lab-actions"><button data-role="reader">Start reader</button><button data-role="writer">Start writer</button></div><div class="rw-resource"><div class="rw-lock">${labState.writerActive?'🔒 WRITE LOCK':labState.activeReaders?`🔓 READ LOCK · ${labState.activeReaders} shared`: '○ UNLOCKED'}</div><div class="rw-database">▤<b>SHARED DATABASE</b><small>${labState.writerActive?'exclusive writer access':labState.activeReaders?'concurrent read access':'available'}</small></div><div class="rw-sync-states"><span>Reader mutex <b>${labState.readerMutex}</b></span><span>Resource semaphore <b>${labState.semaphore}</b></span></div><div class="rw-participants"><section><h4>READERS</h4>${readers}</section><section><h4>WRITERS</h4>${writers}</section></div></div><div class="rw-queues"><div><b>Waiting readers (${labState.waitingReaders.length})</b><span>${labState.waitingReaders.map(id=>`R${id}`).join(' · ')||'—'}</span></div><div><b>Waiting writers (${labState.waitingWriters.length})</b><span>${labState.waitingWriters.map(id=>`W${id}`).join(' · ')||'—'}</span></div></div><div class="lab-counters"><span>Read sections<strong>${labState.completedReads}</strong></span><span>Write sections<strong>${labState.completedWrites}</strong></span><span>Waiting<strong>${labState.waiting}</strong></span></div>`;
    } else {
        const cx=220,cy=168,r=122,nr=labState.philosophers.length;
        const waitEdges=(labState.waitEdges||[]).map(([p,owner,f])=>{const ap=(-90+p*360/nr)*Math.PI/180,af=(-90+(f+.5)*360/nr)*Math.PI/180;return `<line x1="${cx+Math.cos(ap)*r}" y1="${cy+Math.sin(ap)*r}" x2="${cx+Math.cos(af)*72}" y2="${cy+Math.sin(af)*72}" class="wait-edge ${labState.deadlock?'cycle':''}" marker-end="url(#wait-arrow)"/>`;}).join('');
        const forks=labState.forkOwners.map((owner,i)=>{const a=(-90+(i+.5)*360/nr)*Math.PI/180;return `<div class="fork ${owner>=0?'held':''}" style="left:${cx+Math.cos(a)*72-15}px;top:${cy+Math.sin(a)*72-15}px">${owner>=0?`P${owner}`:'🍴'}</div>`;}).join('');
        const people=labState.philosophers.map(p=>{const a=(-90+p.id*360/nr)*Math.PI/180;const owner=p.blockedOn>=0?labState.forkOwners[p.blockedOn]:-1;return `<button class="philosopher ${p.state.toLowerCase()}" data-philosopher="${p.id}" style="left:${cx+Math.cos(a)*r-39}px;top:${cy+Math.sin(a)*r-32}px"><b>P${p.id}</b><span>${p.state}</span><small>${p.state==='HUNGRY'&&p.blockedOn>=0?`waits fork ${p.blockedOn}${owner>=0?` · held by P${owner}`:''}`:`meals ${p.meals}`}</small></button>`;}).join('');
        $('.lab-visual',root).innerHTML=`<div class="lab-actions"><button data-dp-all>Start all thinking philosophers</button><span class="deadlock-indicator ${labState.deadlock?'deadlocked':''}">${labState.deadlock?'DEADLOCK DETECTED':`${labState.hungry} hungry · ${labState.completedMeals} meals completed`}</span></div><div class="dining-table"><svg class="wait-graph-lines" viewBox="0 0 440 340"><defs><marker id="wait-arrow" markerWidth="7" markerHeight="7" refX="6" refY="3.5" orient="auto"><path d="M0 0L7 3.5L0 7Z" fill="${labState.deadlock?'#b44545':'#bd8c2d'}"/></marker></defs>${waitEdges}</svg>${forks}<div class="table-center">DINING<br>TABLE<small>shared meal resource</small></div>${people}</div><div class="dining-help">Arrows show philosopher → requested fork; fork labels show the current owner. Click a philosopher to start or stop it.</div>`;
    }
    const ev=labState.events||[],last=ev.length?ev[ev.length-1]:null;
    const activeLine=last&&last.line?last.line:labState.activeLine;
    const header=$('.lab-code header',root);header.innerHTML=`<span>▣</span> synchronization.c <small class="lab-active-event">${esc(last?`${last.kind} · line ${last.line}`:labState.activeEvent||'idle')}</small><b>C</b>`;
    const lines=labState.code||[];$('.lab-code pre',root).innerHTML=lines.map((line,i)=>`<code class="code-line ${i+1===activeLine?'active':''}" data-line="${i+1}"><span class="line-no">${i+1}</span>${labHighlight(line)}</code>`).join('');
    const activeCode=$('.lab-code code.active',root);if(activeCode)activeCode.scrollIntoView({block:'nearest'});
    const explainEvent=x=>x.kind==='deadlock'?'The wait-for graph contains a cycle: every philosopher holds one fork and waits for another.':x.kind==='wait'?(labKind==='rw'?'The shared resource is occupied; the active preference policy controls which waiter proceeds next.':'This philosopher cannot acquire the requested fork until its current owner releases it.'):x.kind==='lock_acquire'?'The participant acquired the displayed lock or fork.':x.kind==='critical_section'?'The participant is inside the protected read, write, or eating section.':'';
    $('.lab-events div',root).innerHTML=ev.slice().reverse().map(x=>`<div><time>t=${x.time}</time><span class="lab-event-kind">${esc(x.kind)} · L${x.line}</span><span>${esc(x.message)}${explainEvent(x)?`<small class="event-explanation">${esc(explainEvent(x))}</small>`:''}</span></div>`).join('')||'<div>No synchronization events yet.</div>';
}

async function fsRequest(action, data) {
    const response = await fetch('/api/fs/' + action, {method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(data)});
    const result = await response.json();
    if (!response.ok) throw Error(result.error || 'Filesystem request failed');
    return result;
}
function treeHtml(node, depth=0) {
    const kids=(node.children||[]).filter(x=>x.type==='folder');
    return `<button class="fs-tree-item" style="--depth:${depth}" data-fspath="${esc(node.path||'/')}">${node.name==='Root'?'⌂': '▸'} ${esc(node.name)}</button>${kids.map(x=>treeHtml(x,depth+1)).join('')}`;
}
async function loadExplorer(path, push=true) {
    try {
        if(push&&path!==fsPath){fsBack.push(fsPath);fsForward=[];}
        fsPath=path;fsListing=await fsRequest('list',{path});fsSelection=null;drawExplorer();
    } catch(e){if(path!=='/'&&e.message.includes('Virtual directory not found')){fsPath='/';fsBack=[];fsForward=[];await loadExplorer('/',false);toast('That folder no longer exists; returned to the virtual root.');}else toast(e.message);}
}
function drawExplorer(results=null) {
    const root=$('.fs-explorer');if(!root)return;
    const entries=results||fsListing?.entries||[];
    fsDisplayed=entries;
    $('#fs-breadcrumb',root).innerHTML=(fsPath==='/'?['']:fsPath.split('/').filter(Boolean)).map((part,i,all)=>`<button data-fspath="/${all.slice(0,i+1).join('/')}">${esc(part||'Root')}</button>`).join('<span>›</span>')||'<button data-fspath="/">Root</button>';
    $('#fs-tree',root).innerHTML=treeHtml(fsListing.tree);
    $('#fs-items',root).innerHTML=entries.length?entries.map(item=>`<button class="fs-item ${fsSelection?.name===item.name?'selected':''}" data-fsname="${esc(item.name)}" data-fstype="${item.type}" data-fspath="${esc(item.path)}"><span class="fs-icon">${item.type==='folder'?'📁':'▤'}</span><b>${esc(item.name)}</b><small>${item.type==='folder'?'Folder':`${item.size} bytes`}</small></button>`).join(''):'<div class="fs-empty">This folder is empty.</div>';
    $('#fs-usage',root).textContent=`${fsListing.used} B used · ${Math.max(0,fsListing.capacity-fsListing.used)} B free`;
    $('#fs-usagebar',root).style.width=`${Math.min(100,100*fsListing.used/fsListing.capacity)}%`;
    $('#fs-details',root).innerHTML=fsSelection?`<h3>${fsSelection.type==='folder'?'📁':'▤'} ${esc(fsSelection.name)}</h3><p>${fsSelection.type==='folder'?'Folder':'Text document'} · ${fsSelection.size} bytes</p><p>Modified: ${fsSelection.modified}</p><div class="fs-actions"><button data-fsact="open">${fsSelection.type==='folder'?'Open folder':'Open in Text Editor'}</button><button data-fsact="rename">Rename</button><button data-fsact="delete">Delete</button></div>`:'<p>Select a file or folder to see its details.</p>';
}
function buildExplorer(body) {
    fsPath='/';fsBack=[];fsForward=[];fsListing=null;fsSelection=null;
    body.innerHTML=`<div class="fs-explorer"><div class="fs-toolbar"><button data-fsnav="back" title="Back">←</button><button data-fsnav="forward" title="Forward">→</button><button data-fsnav="parent" title="Parent">↑</button><div id="fs-breadcrumb" class="fs-breadcrumb"></div><input id="fs-search" placeholder="Search files and folders"><button data-fsact="folder">New folder</button><button data-fsact="file">New text file</button></div><div class="fs-layout"><aside class="fs-sidebar"><h3>Locations</h3><div id="fs-tree"></div><div class="fs-storage"><small>SIMULATED STORAGE</small><div class="fs-meter"><i id="fs-usagebar"></i></div><span id="fs-usage"></span></div></aside><section class="fs-content"><div id="fs-items" class="fs-items"></div></section><aside id="fs-details" class="fs-details"><p>Select a file or folder to see its details.</p></aside></div></div>`;
    const root=$('.fs-explorer',body);
    root.onclick=action(async e=>{
        const nav=e.target.closest('[data-fsnav]');if(nav){const k=nav.dataset.fsnav;if(k==='parent'&&fsPath!=='/')await loadExplorer(fsPath.split('/').slice(0,-1).join('/')||'/');if(k==='back'&&fsBack.length){fsForward.push(fsPath);fsPath=fsBack.pop();await loadExplorer(fsPath,false);}if(k==='forward'&&fsForward.length){fsBack.push(fsPath);fsPath=fsForward.pop();await loadExplorer(fsPath,false);}return;}
        const item=e.target.closest('[data-fsname]');if(item){const found=fsDisplayed.find(x=>x.name===item.dataset.fsname);if(found){if(found.type==='folder'&&e.detail===2)await loadExplorer(found.path);else{fsSelection=found;fsSelectionParent=found.path.split('/').slice(0,-1).join('/')||'/';drawExplorer();}}return;}
        const crumb=e.target.closest('[data-fspath]');if(crumb){await loadExplorer(crumb.dataset.fspath);return;}
        const act=e.target.closest('[data-fsact]')?.dataset.fsact;if(!act)return;
        if(act==='folder'||act==='file'){const name=prompt(act==='folder'?'Folder name':'Text file name');if(name){await fsRequest('create',{path:fsPath,name,type:act==='folder'?'folder':'text'});await loadExplorer(fsPath,false);}return;}
        if(!fsSelection)return;
        if(act==='open'&&fsSelection.type==='folder'){await loadExplorer(fsSelection.path);return;}
        if(act==='open'){await openApp('Editor',fsSelection);return;}
        if(act==='save'){await fsRequest('save',{path:fsSelectionParent,name:fsSelection.name,content:$('#fs-editor',root).value});await loadExplorer(fsPath,false);return;}
        if(act==='rename'){const name=prompt('New name',fsSelection.name);if(name){await fsRequest('rename',{path:fsSelectionParent,name:fsSelection.name,newName:name});await loadExplorer(fsPath,false);}return;}
        if(act==='delete'&&confirm(`Delete ${fsSelection.name}?`)){await fsRequest('delete',{path:fsSelectionParent,name:fsSelection.name});await loadExplorer(fsPath,false);}
    });
    root.ondblclick=action(async e=>{const item=e.target.closest('[data-fsname]');if(!item)return;const found=fsDisplayed.find(x=>x.name===item.dataset.fsname);if(!found)return;if(found.type==='folder'){await loadExplorer(found.path);return;}fsSelection=found;fsSelectionParent=found.path.slice(0,found.path.lastIndexOf('/'))||'/';drawExplorer();await openApp('Editor',found);});
    $('#fs-search',root).oninput=action(async e=>{const q=e.target.value;if(!q){drawExplorer();return;}const found=await fsRequest('search',{query:q});drawExplorer(found.results);});
    loadExplorer('/',false);
}

function buildInspector(body) {
    body.innerHTML = `<div class="inspector-head"><div><div class="eyebrow">KERNEL / LIVE INSPECTION</div><h1>Process & scheduling inspector</h1></div><span class="head-note">One CPU · deterministic ticks</span></div>
<div class="toolbar"><button id="play" class="primary">Play</button><button id="step" title="Execute exactly one tick">Step +1</button><button id="reset">Reset</button><span class="divider"></span><label>Scheduler <select id="algorithm"><option value="FCFS">FCFS</option><option value="RR">Round Robin</option><option value="LIFO">LIFO (educational)</option><option value="PRIORITY">Priority</option></select></label><label id="quantum-label">Quantum <input id="quantum" type="number" min="1" max="100" value="2"></label><span class="divider"></span><label>Speed <select id="speed"><option value="1400">Slow</option><option value="700" selected>Normal</option><option value="200">Fast</option></select></label></div>
<div class="summary" id="summary"></div><nav class="tabs" aria-label="Inspector sections"><button class="active" data-tab="live">Live execution</button><button data-tab="pcbs">Process table</button><button data-tab="events">Event log</button></nav>
<div class="pane" id="live"><div class="flow"><section><h2 class="section-heading" id="queue-title">READY QUEUE</h2><div class="queuebox"><div id="queue"></div><div class="queue-caption" id="queue-caption"></div></div></section><section><h2 class="section-heading">CPU / DISPATCH TARGET</h2><div class="cpu" id="cpu"></div></section></div><div class="timeline-head"><h2 class="section-heading">EXECUTION TIMELINE</h2><span>Last 2,000 ticks · scroll horizontally</span></div><div id="timeline" class="timeline"></div><form class="workload-form" id="create"><label>Name <input name="name" required maxlength="60" value="Worker"></label><label>Burst <input name="burst" type="number" min="1" max="1000" value="5" required></label><label id="priority-label" hidden>Priority <input name="priority" type="number" min="0" max="1000" value="5"></label><button class="primary">Create process</button><button type="button" class="demo" id="demo">Load demo workload</button></form><p class="hint" id="setup-hint">Choose a scheduler, load the demo, then step through execution.</p></div>
<div class="pane" id="pcbs" hidden><h2 class="section-heading">PROCESS CONTROL BLOCKS / SELECT A ROW TO INSPECT</h2><div style="overflow:auto"><table><thead><tr><th>PID / name</th><th>State</th><th>Arrival</th><th>Burst</th><th>Left</th><th>Waiting</th><th>First</th><th>End</th><th></th></tr></thead><tbody id="pcb-rows"></tbody></table></div><div id="pcb-detail" class="pcb-detail">Select a process to inspect its PCB.</div></div><div class="pane" id="events" hidden><h2 class="section-heading">ENGINE EVENTS / NEWEST FIRST / LAST 500</h2><div class="log" id="log"></div></div>`;
    $('#play').onclick = action(async () => {
        if (playing) {
            await pause();
            render();
        } else {
            playing = true;
            render();
            schedule();
        }
    });
    $('#step').onclick = action(async () => {
        await pause();
        await api('tick', {});
    });
    $('#reset').onclick = action(async () => {
        await pause();
        await api('reset', {});
        selectedPid = null;
        render();
    });
    const configure = action(async () => {
        try {
            await api('config', {
                algorithm: $('#algorithm').value,
                quantum: Number($('#quantum').value)
            });
        } finally {
            render();
        }
    });
    $('#algorithm').onchange = configure;
    $('#quantum').onchange = configure;
    $('#demo').onclick = action(async () => {
        await pause();
        await api('demo', {});
    });
    $('#create').onsubmit = action(async e => {
        e.preventDefault();
        const data = new FormData(e.target);
        await api('processes', {
            name: data.get('name'),
            burst: Number(data.get('burst')),
            priority: Number(data.get('priority') || 5)
        });
    });
    $('.tabs').onclick = e => {
        const b = e.target.closest('[data-tab]');
        if (!b) return;
        document.querySelectorAll('.tabs button').forEach(x => x.classList.toggle('active', x === b));
        document.querySelectorAll('.pane').forEach(x => x.hidden = x.id !== b.dataset.tab);
    };
    $('#pcb-rows').onclick = action(async e => {
        const kill = e.target.closest('[data-kill]');
        if (kill) {
            await api('kill', {
                pid: Number(kill.dataset.kill)
            });
            return;
        }
        const row = e.target.closest('[data-pid]');
        if (row) {
            selectedPid = Number(row.dataset.pid);
            render();
        }
    });
}

function render() {
    if (!state) return;
    $('#clock').textContent = `t = ${state.clock.toString().padStart(4,'0')}`;
    for (const r of windows.values()) {
        const p = r.generation === state.generation ? state.processes.find(p => p.pid === r.pid) : null;
        $('.workload', r.el).textContent = r.pid ? (p ? `P${p.pid} · ${p.state} · ${p.remaining}/${p.burst} ticks remaining${p.state==='TERMINATED'?' · Window remains usable':''}` : 'Previous simulation workload · window remains usable') : 'Simulation viewer · no CPU workload';
    }
    if (!$('#summary')) return;
    const s = state,
        q = s.queue,
        run = s.processes.find(p => p.pid === s.running);
    $('#play').textContent = playing ? 'Pause' : 'Play';
    $('#step').disabled = playing;
    $('#algorithm').value = s.algorithm;
    $('#quantum').value = s.quantum;
    $('#algorithm').disabled = $('#quantum').disabled = s.processes.length > 0;
    $('#quantum-label').style.display = s.algorithm === 'RR' ? 'flex' : 'none';
    $('#priority-label').hidden = s.algorithm !== 'PRIORITY';
    $('#demo').disabled = s.processes.length > 0 || s.clock !== 0;
    $('#summary').innerHTML = `<span>Clock<strong>${s.clock}</strong></span><span>Ready<strong>${s.metrics.ready}</strong></span><span>Terminated<strong>${s.metrics.terminated}</strong></span><span>CPU use<strong>${s.metrics.utilization.toFixed(0)}%</strong></span><span>Avg wait<strong>${s.metrics.averageWaiting.toFixed(1)}</strong></span><span class="playstate">${playing?'RUNNING':'PAUSED'}</span>`;
    $('#queue-title').textContent = s.algorithm === 'FCFS' ? 'READY QUEUE / SINGLY LINKED LIST' : s.algorithm === 'RR' ? 'READY QUEUE / CIRCULAR ARRAY' : s.algorithm === 'LIFO' ? 'READY STACK / LIFO · TOP SELECTED NEXT' : 'READY MIN-HEAP / PRIORITY → ARRIVAL → PID';
    if (s.algorithm === 'LIFO') {
        const stack = q.stack || [];
        $('#queue').innerHTML = stack.length ? `<div class="stack-view"><b class="structure-label">TOP ↓</b>${stack.slice().reverse().map((pid,i)=>`<div class="structure-node ${i===0?'top-node':''}" style="--process:${color(pid)}">P${pid}</div>`).join('')}<span class="structure-label">BOTTOM</span></div>` : '<div class="structure-empty">Stack empty · ready for arrivals</div>';
        $('#queue-caption').textContent = `size: ${stack.length} · most recently ready process dispatches first · LIFO may starve older work`;
    } else if (s.algorithm === 'PRIORITY') {
        const heap = q.heap || [], swaps = q.swaps || [], levels = heap.length ? Math.floor(Math.log2(heap.length)) + 1 : 0;
        const treeWidth = Math.max(460, Math.pow(2, Math.max(0, levels - 1)) * 116), treeHeight = Math.max(80, levels * 88 + 18);
        const points = heap.map((node,i)=>{const level=Math.floor(Math.log2(i+1)),slot=i-(Math.pow(2,level)-1);return {node,i,x:treeWidth*(slot+.5)/Math.pow(2,level),y:38+level*86};});
        const changed = new Set(swaps.flat());
        const edges = points.slice(1).map(p=>{const parent=points[Math.floor((p.i-1)/2)];return `<line class="heap-edge" x1="${parent.x}" y1="${parent.y+25}" x2="${p.x}" y2="${p.y-25}" marker-end="url(#heap-arrow)"/>`;}).join('');
        const nodes = points.map(p=>`<g class="heap-svg-node ${p.i===0?'heap-root':''} ${changed.has(p.i)?'heap-swapped':''}" style="--process:${color(p.node.pid)}"><rect x="${p.x-43}" y="${p.y-25}" width="86" height="50" rx="7"/><text x="${p.x}" y="${p.y-3}" text-anchor="middle">P${p.node.pid}</text><text class="heap-priority" x="${p.x}" y="${p.y+14}" text-anchor="middle">priority ${p.node.priority}</text></g>`).join('');
        const legend = `<div class="heap-legend"><span><i class="legend-root"></i>Root · highest priority</span><span><i class="legend-edge"></i>Parent → child</span><span><i class="legend-swap"></i>Heapify movement</span></div>`;
        $('#queue').innerHTML = heap.length ? `<div class="heap-tree"><svg class="heap-svg" width="${treeWidth}" height="${treeHeight}" viewBox="0 0 ${treeWidth} ${treeHeight}" role="img" aria-label="Binary min-heap tree"><defs><marker id="heap-arrow" markerWidth="8" markerHeight="8" refX="6" refY="4" orient="auto"><path d="M0 0L8 4L0 8Z" fill="#78909b"/></marker></defs>${edges}${nodes}</svg></div><div class="heap-array"><b>Heap array · ${q.heapOperation||'ready'}</b>${heap.map((n,i)=>`<span class="${changed.has(i)?'array-swapped':''}">${i}: P${n.pid} · p${n.priority}</span>`).join('')}</div>${legend}` : '<div class="structure-empty">Heap empty · create a process</div>';
        $('#queue-caption').textContent = `size: ${heap.length} · root selected first · ties: arrival time, then PID`;
    } else {
    const cells = s.algorithm === 'FCFS' ? q.order : q.slots;
    const w = Math.max(340, cells.length * 86 + 20);
    let svg = `<svg width="${w}" height="85" viewBox="0 0 ${w} 85" role="img" aria-label="${s.algorithm} ready queue"><defs><marker id="arrow" markerWidth="6" markerHeight="6" refX="5" refY="3" orient="auto"><path d="M0 0L6 3L0 6" fill="#78909b"/></marker></defs>`;
    const latest = s.events.slice(-10).map(e => e.message).join(' ');
    cells.forEach((pid, i) => {
        let x = 8 + i * 86;
        const front = s.algorithm === 'FCFS' ? i === 0 : i === q.front;
        const rear = s.algorithm === 'FCFS' ? i === cells.length - 1 : i === q.rear;
        svg += `<text x="${x+33}" y="12" text-anchor="middle" font-size="10" fill="#647780">${s.algorithm==='RR'?'['+i+']':'node '+pid}</text><rect x="${x}" y="21" width="67" height="32" rx="4" fill="${pid<0?'#f1f4f3':color(pid)}" stroke="${pid>=0&&latest.includes('enqueue(P'+pid+')')?'#263f4b':'#d8e1e3'}" stroke-width="${pid>=0&&latest.includes('enqueue(P'+pid+')')?2:1}"/><text x="${x+33}" y="42" text-anchor="middle" font-family="Consolas,monospace" font-size="12" fill="${pid<0?'#86959c':'white'}">${pid<0?'empty':'P'+pid}</text>${i<cells.length-1?`<path d="M${x+69} 37h14" stroke="#78909b" marker-end="url(#arrow)"/>`:''}<text x="${x+33}" y="69" text-anchor="middle" font-size="10" fill="#42667a">${front&&rear?'front / rear':front?'front':rear?'rear':''}</text>`;
    });
    if (s.algorithm === 'RR') svg += `<path d="M${8+(cells.length-1)*86+67} 53v26H8V56" fill="none" stroke="#9aadb5" stroke-dasharray="3 3" marker-end="url(#arrow)"/>`;
    if (!cells.length) svg += '<text x="12" y="42" fill="#758991" font-size="13">Queue empty · create or load a workload</text>';
    svg += '</svg>';
    $('#queue').innerHTML = svg;
    $('#queue-caption').textContent = s.algorithm === 'FCFS' ? `front: ${q.front<0?'null':'P'+q.front}   rear: ${q.rear<0?'null':'P'+q.rear}   nodes: ${q.size}   → CPU` : `front: ${q.front}   rear (next insert): ${q.rear}   size: ${q.size}/${q.capacity}   last slot → slot 0`;
    }
    $('#cpu').innerHTML = run ? `<small>RUNNING</small><strong style="color:${color(run.pid)}">P${run.pid}</strong><span>${esc(run.name)}${s.algorithm==='PRIORITY'?` · priority ${run.priority}`:''}</span><progress max="${run.burst}" value="${run.burst-run.remaining}"></progress><small>${run.remaining} ticks remaining${s.algorithm==='RR'?` · q ${s.quantumUsed}/${s.quantum}`:''}</small>` : `<small>CPU AVAILABLE</small><strong>Idle</strong><small>${q.size?'Next process dispatches on the next tick.':'Waiting for a ready process.'}</small>`;
    const timeline = $('#timeline'),
        follow = timeline.scrollLeft + timeline.clientWidth >= timeline.scrollWidth - 8;
    const segments = [];
    for (const h of s.history) {
        const last = segments.at(-1);
        if (last && last.pid === h.pid && last.end === h.time) last.end++;
        else segments.push({
            pid: h.pid,
            start: h.time,
            end: h.time + 1
        });
    }
    timeline.innerHTML = segments.length ? segments.map(h => `<div class="segment" style="background:${color(h.pid)};width:${Math.max(46,(h.end-h.start)*31)}px" data-end="${h.end}" title="${h.pid<0?'Idle':'P'+h.pid}: [${h.start}, ${h.end})">${h.pid<0?'Idle':'P'+h.pid}<span>${h.start}</span></div>`).join('') : '<div class="empty">No execution yet. Step advances the clock by exactly one tick.</div>';
    if (follow) timeline.scrollLeft = timeline.scrollWidth;
    const queueEvent = s.events.slice().reverse().find(e => /^(enqueue|dequeue|remove)\(/.test(e.message));
    $('#setup-hint').textContent = queueEvent ? `Last queue operation · t=${queueEvent.time}: ${queueEvent.message}. Reset to change scheduler.` : 'Choose a scheduler, load the demo, then step through execution.';
    $('#pcb-rows').innerHTML = s.processes.map(p => `<tr data-pid="${p.pid}" tabindex="0"><td><span class="process-dot" style="background:${color(p.pid)}"></span><span class="mono">P${p.pid}</span> ${esc(p.name)}</td><td class="state ${p.state}">${p.state}</td><td>${p.arrival}</td><td>${p.burst}</td><td>${p.remaining}</td><td>${p.waiting}</td><td>${p.first<0?'—':p.first}</td><td>${p.completion<0?'—':p.completion}</td><td>${p.state!=='TERMINATED'?`<button data-kill="${p.pid}">Kill</button>`:esc(p.reason)}</td></tr>`).join('') || '<tr><td colspan="9">No processes created.</td></tr>';
    const selected = s.processes.find(p => p.pid === selectedPid);
    $('#pcb-detail').textContent = selected ? Object.entries(selected).map(([k, v]) => `${k}: ${v}`).join('  |  ') : 'Select a process to inspect its PCB.';
    const explanation = e => {
        if (e.message.includes('Time quantum expired')) return 'The process used its full quantum, so round-robin returns it to the rear of the ready queue.';
        if (e.message.startsWith('dequeue(')) return s.algorithm === 'FCFS' ? 'FCFS dispatches the process that has waited longest in the ready queue.' : 'The scheduler removes the next process according to the selected queue policy.';
        if (e.message.includes('CPU idle')) return 'No process was ready to run during this tick.';
        if (e.message.startsWith('extract_top(')) return 'Priority scheduling chooses the lowest priority value; ties keep arrival and PID order.';
        if (e.message.startsWith('pop(')) return 'LIFO chooses the most recently added ready process.';
        if (e.message.includes('deadlock')) return 'Every philosopher is waiting for a fork held by another, forming a wait-for cycle.';
        if (e.message.includes('waiting')) return 'The required shared resource is held, so this participant blocks until it becomes available.';
        return '';
    };
    $('#log').innerHTML = s.events.slice().reverse().map(e => `<div><time>t=${e.time}</time><span>${esc(e.message)}${explanation(e) ? `<small class="event-explanation">${esc(explanation(e))}</small>` : ''}</span></div>`).join('') || '<div>No events yet.</div>';
}

function buildCalculator(body) {
    body.innerHTML = '<div class="calculator"><div class="calc-display" aria-live="polite">0</div><div class="calc-keys"></div></div>';
    let display = '0',
        left = null,
        op = null,
        fresh = true;
    const output = $('.calc-display', body);
    const calculate = () => {
        if (op === null) return;
        const right = Number(display);
        display = String(op === '+' ? left + right : op === '−' ? left - right : op === '×' ? left * right : right === 0 ? 'Error' : left / right);
        if (display !== 'Error') display = String(Number(Number(display).toPrecision(12)));
        op = null;
        left = null;
        fresh = true;
    };
    for (const key of ['C', '±', '⌫', '÷', '7', '8', '9', '×', '4', '5', '6', '−', '1', '2', '3', '+', '0', '.', '=', 'AC']) {
        const b = document.createElement('button');
        b.textContent = key;
        if (key === '=') b.className = 'primary';
        b.onclick = () => {
            if (key === 'C' || key === 'AC') {
                display = '0';
                op = left = null;
                fresh = true;
            } else if (key === '±') display = String(-Number(display));
            else if (key === '⌫') display = display.slice(0, -1) || '0';
            else if ('0123456789.'.includes(key)) {
                if (fresh || display === 'Error') {
                    display = key === '.' ? '0.' : key;
                    fresh = false;
                } else if (key !== '.' || !display.includes('.')) display = display === '0' && key !== '.' ? key : (display + key).slice(0, 16);
            } else if (key === '=') {
                calculate();
            } else {
                if (op && !fresh) calculate();
                left = Number(display);
                op = key;
                fresh = true;
            }
            output.textContent = display;
        };
        $('.calc-keys', body).append(b);
    }
}

function buildTerminal(body) {
    body.innerHTML = '<div class="terminal"><pre>OScope terminal — simulated commands only.\nType help for available commands.</pre><form><span>oscope &gt;</span><input aria-label="Terminal command" autocomplete="off" spellcheck="false"></form></div>';
    const out = $('pre', body),
        input = $('input', body);
    $('form', body).onsubmit = async e => {
        e.preventDefault();
        const line = input.value.trim();
        input.value = '';
        if (!line) return;
        const [command, ...args] = line.split(/\s+/);
        out.textContent += '\n> ' + line + '\n';
        try {
            if (command === 'clear') {
                out.textContent = '';
                return;
            }
            let result;
            if (command === 'help') result = 'help | ps | status | clear | kill PID | create NAME BURST\nExample: create Background worker 5\nApplication windows remain usable when their CPU bursts finish.';
            else if (command === 'ps') {
                await api('state');
                result = state.processes.map(p => `P${p.pid}  ${p.state.padEnd(10)} ${p.remaining}/${p.burst}  ${p.name}`).join('\n') || 'No processes.';
            } else if (command === 'status') {
                await api('state');
                result = `t=${state.clock}  scheduler=${state.algorithm}  CPU=${state.running<0?'idle':'P'+state.running}  ready=${state.queue.size}`;
            } else if (command === 'kill') {
                if (args.length !== 1 || !/^P?\d+$/.test(args[0])) throw Error('Usage: kill PID');
                await api('kill', {
                    pid: Number(args[0].replace('P', ''))
                });
                result = 'Process terminated.';
            } else if (command === 'create') {
                if (args.length < 2 || !/^\d+$/.test(args.at(-1))) throw Error('Usage: create NAME BURST');
                const burst = Number(args.pop());
                await api('processes', {
                    name: args.join(' '),
                    burst
                });
                result = 'Created P' + state.processes.at(-1).pid;
            } else result = 'Unknown command. Type help.';
            out.textContent += result + '\n';
        } catch (err) {
            out.textContent += 'Error: ' + err.message + '\n';
        }
        if (out.textContent.length > 20000) out.textContent = out.textContent.slice(-18000);
        $('.terminal', body).scrollTop = 100000;
    };
}
for (const [key, app] of Object.entries(apps)) {
    const b = document.createElement('button');
    b.innerHTML = `<span class="appicon">${icon(key,25)}</span>${app.name}`;
    b.onclick = action(() => openApp(key));
    $('#launchers').append(b);
}
$('#home').onclick = $('#inspector-shortcut').onclick = action(() => openApp('Inspector'));
window.addEventListener('resize', () => windows.forEach(r => clamp(r.el)));
document.addEventListener('keydown', e => {
    const row = e.target.closest('[data-pid]');
    if (row && e.key === 'Enter') {
        selectedPid = Number(row.dataset.pid);
        render();
    }
});
api('state').then(() => openApp('Inspector')).catch(e => {
    $('#connection').textContent = 'Engine unavailable';
    toast(e.message);
});
// Read-only refresh also reflects terminal commands and other local clients.
setInterval(() => {
    if (!playing) api('state').catch(() => {
        $('#connection').textContent = 'Engine unavailable';
    });
    if (guideReady && windows.size) refreshGuide().catch(() => {});
}, 1500);
