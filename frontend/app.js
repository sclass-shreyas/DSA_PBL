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
    Concurrency: 'M5 5h4v4H5zM15 15h4v4h-4zM7 9v3h10v3M17 5v4h-4'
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
        burst: 8
    },
    Terminal: {
        name: 'Terminal',
        burst: 6
    },
    Files: {
        name: 'File Explorer'
    },
    Concurrency: {
        name: 'Concurrency Lab'
    }
};
let state, playing = false,
    timer = null,
    chain = Promise.resolve(),
    z = 10,
    serial = 0,
    selectedPid = null;
let labKind='rw', labPlaying=false, labTimer=null, labState=null, labChain=Promise.resolve();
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
async function openApp(key) {
    if (key === 'Inspector' || key === 'Concurrency') {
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
            name: apps[key].name,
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
    const isConcurrency=key==='Concurrency';
    w.style.width = (isInspector ? 1080 : isConcurrency ? 1150 : key === 'Calculator' ? 310 : 560) + 'px';
    w.style.height = (isInspector ? 630 : isConcurrency ? 700 : key === 'Calculator' ? 424 : 390) + 'px';
    w.style.left = (isInspector ? 130 : 200 + (id % 5) * 35) + 'px';
    w.style.top = (isInspector ? 18 : 55 + (id % 5) * 22) + 'px';
    w.innerHTML = `<div class="titlebar">${icon(key,17)}<strong>${apps[key].name}</strong><div class="window-controls"><button title="Minimize" aria-label="Minimize">−</button><button title="Maximize" aria-label="Maximize">□</button><button class="close" title="Close" aria-label="Close">×</button></div></div><div class="window-body"></div><div class="workload"></div>`;
    $('#desktop').append(w);
    windows.set(id, {
        el: w,
        key,
        pid,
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
        if (key === 'Concurrency') { labPlaying=false; clearTimeout(labTimer); }
        const r = windows.get(id);
        const p = state?.processes.find(p => p.pid === pid);
        if (r.generation === state.generation && p && p.state !== 'TERMINATED') await api('kill', {
            pid
        });
        w.remove();
        windows.delete(id);
        taskList();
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
    else if (isConcurrency) buildConcurrencyLab(body);
    else if (key === 'Calculator') buildCalculator(body);
    else if (key === 'Editor') {
        body.innerHTML = '<div class="app-toolbar"><button class="new">New document</button><button class="clear">Clear</button><span>Untitled · session only</span></div><textarea class="editor" aria-label="Document text" placeholder="Start writing…" spellcheck="false"></textarea>';
        $('.new', body).onclick = $('.clear', body).onclick = () => {
            $('textarea', body).value = '';
            $('textarea', body).focus();
        };
    } else if (key === 'Terminal') buildTerminal(body);
    else buildExplorer(body);
    render();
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
    $('.lab-events div',root).innerHTML=ev.slice().reverse().map(x=>`<div><time>t=${x.time}</time><span class="lab-event-kind">${esc(x.kind)} · L${x.line}</span><span>${esc(x.message)}</span></div>`).join('')||'<div>No synchronization events yet.</div>';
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
    } catch(e){toast(e.message);}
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
    $('#fs-details',root).innerHTML=fsSelection?`<h3>${fsSelection.type==='folder'?'📁':'▤'} ${esc(fsSelection.name)}</h3><p>${fsSelection.type==='folder'?'Folder':'Text document'} · ${fsSelection.size} bytes</p><p>Modified: ${fsSelection.modified}</p><div class="fs-actions"><button data-fsact="open">${fsSelection.type==='folder'?'Open folder':'Open / edit'}</button><button data-fsact="rename">Rename</button><button data-fsact="delete">Delete</button></div>${fsSelection.type==='text'&&fsSelection.editing?`<textarea id="fs-editor" maxlength="4096">${esc(fsSelection.content||'')}</textarea><button data-fsact="save" class="primary">Save</button>`:''}`:'<p>Select a file or folder to see its details.</p>';
}
function buildExplorer(body) {
    body.innerHTML=`<div class="fs-explorer"><div class="fs-toolbar"><button data-fsnav="back" title="Back">←</button><button data-fsnav="forward" title="Forward">→</button><button data-fsnav="parent" title="Parent">↑</button><div id="fs-breadcrumb" class="fs-breadcrumb"></div><input id="fs-search" placeholder="Search files and folders"><button data-fsact="folder">New folder</button><button data-fsact="file">New text file</button></div><div class="fs-layout"><aside class="fs-sidebar"><h3>Locations</h3><div id="fs-tree"></div><div class="fs-storage"><small>SIMULATED STORAGE</small><div class="fs-meter"><i id="fs-usagebar"></i></div><span id="fs-usage"></span></div></aside><section class="fs-content"><div id="fs-items" class="fs-items"></div></section><aside id="fs-details" class="fs-details"><p>Select a file or folder to see its details.</p></aside></div></div>`;
    const root=$('.fs-explorer',body);
    root.onclick=action(async e=>{
        const nav=e.target.closest('[data-fsnav]');if(nav){const k=nav.dataset.fsnav;if(k==='parent'&&fsPath!=='/')await loadExplorer(fsPath.split('/').slice(0,-1).join('/')||'/');if(k==='back'&&fsBack.length){fsForward.push(fsPath);fsPath=fsBack.pop();await loadExplorer(fsPath,false);}if(k==='forward'&&fsForward.length){fsBack.push(fsPath);fsPath=fsForward.pop();await loadExplorer(fsPath,false);}return;}
        const crumb=e.target.closest('[data-fspath]');if(crumb){await loadExplorer(crumb.dataset.fspath);return;}
        const item=e.target.closest('[data-fsname]');if(item){const found=fsDisplayed.find(x=>x.name===item.dataset.fsname);if(found){if(found.type==='folder'&&e.detail===2)await loadExplorer(found.path);else{fsSelection=found;fsSelectionParent=found.path.split('/').slice(0,-1).join('/')||'/';drawExplorer();}}return;}
        const act=e.target.closest('[data-fsact]')?.dataset.fsact;if(!act)return;
        if(act==='folder'||act==='file'){const name=prompt(act==='folder'?'Folder name':'Text file name');if(name){await fsRequest('create',{path:fsPath,name,type:act==='folder'?'folder':'text'});await loadExplorer(fsPath,false);}return;}
        if(!fsSelection)return;
        if(act==='open'&&fsSelection.type==='folder'){await loadExplorer(fsSelection.path);return;}
        if(act==='open'){fsSelection.editing=true;drawExplorer();return;}
        if(act==='save'){await fsRequest('save',{path:fsSelectionParent,name:fsSelection.name,content:$('#fs-editor',root).value});await loadExplorer(fsPath,false);return;}
        if(act==='rename'){const name=prompt('New name',fsSelection.name);if(name){await fsRequest('rename',{path:fsSelectionParent,name:fsSelection.name,newName:name});await loadExplorer(fsPath,false);}return;}
        if(act==='delete'&&confirm(`Delete ${fsSelection.name}?`)){await fsRequest('delete',{path:fsSelectionParent,name:fsSelection.name});await loadExplorer(fsPath,false);}
    });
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
    $('#log').innerHTML = s.events.slice().reverse().map(e => `<div><time>t=${e.time}</time><span>${esc(e.message)}</span></div>`).join('') || '<div>No events yet.</div>';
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
}, 1500);
