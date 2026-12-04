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
    Files: 'M3 7V5h7l2 3h9v12H3z'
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
    }
};
let state, playing = false,
    timer = null,
    chain = Promise.resolve(),
    z = 10,
    serial = 0,
    selectedPid = null;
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
    if (key === 'Inspector') {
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
    w.style.width = (isInspector ? 1080 : key === 'Calculator' ? 310 : 560) + 'px';
    w.style.height = (isInspector ? 630 : key === 'Calculator' ? 424 : 390) + 'px';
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
    else if (key === 'Calculator') buildCalculator(body);
    else if (key === 'Editor') {
        body.innerHTML = '<div class="app-toolbar"><button class="new">New document</button><button class="clear">Clear</button><span>Untitled · session only</span></div><textarea class="editor" aria-label="Document text" placeholder="Start writing…" spellcheck="false"></textarea>';
        $('.new', body).onclick = $('.clear', body).onclick = () => {
            $('textarea', body).value = '';
            $('textarea', body).focus();
        };
    } else if (key === 'Terminal') buildTerminal(body);
    else body.innerHTML = `<div class="file-placeholder">${icon('Files',42)}<h2>File system module</h2><p>File system simulation is not implemented in Phase 1.</p><p>This release focuses on process control blocks, custom queues and CPU scheduling. No host files are shown or modified.</p></div>`;
    render();
}

function buildInspector(body) {
    body.innerHTML = `<div class="inspector-head"><div><div class="eyebrow">KERNEL / LIVE INSPECTION</div><h1>Process & scheduling inspector</h1></div><span class="head-note">One CPU · deterministic ticks</span></div>
<div class="toolbar"><button id="play" class="primary">Play</button><button id="step" title="Execute exactly one tick">Step +1</button><button id="reset">Reset</button><span class="divider"></span><label>Scheduler <select id="algorithm"><option value="FCFS">FCFS</option><option value="RR">Round Robin</option></select></label><label id="quantum-label">Quantum <input id="quantum" type="number" min="1" max="100" value="2"></label><span class="divider"></span><label>Speed <select id="speed"><option value="1400">Slow</option><option value="700" selected>Normal</option><option value="200">Fast</option></select></label></div>
<div class="summary" id="summary"></div><nav class="tabs" aria-label="Inspector sections"><button class="active" data-tab="live">Live execution</button><button data-tab="pcbs">Process table</button><button data-tab="events">Event log</button></nav>
<div class="pane" id="live"><div class="flow"><section><h2 class="section-heading" id="queue-title">READY QUEUE</h2><div class="queuebox"><div id="queue"></div><div class="queue-caption" id="queue-caption"></div></div></section><section><h2 class="section-heading">CPU / DISPATCH TARGET</h2><div class="cpu" id="cpu"></div></section></div><div class="timeline-head"><h2 class="section-heading">EXECUTION TIMELINE</h2><span>Last 2,000 ticks · scroll horizontally</span></div><div id="timeline" class="timeline"></div><form class="workload-form" id="create"><label>Name <input name="name" required maxlength="60" value="Worker"></label><label>Burst <input name="burst" type="number" min="1" max="1000" value="5" required></label><button class="primary">Create process</button><button type="button" class="demo" id="demo">Load demo workload</button></form><p class="hint" id="setup-hint">Choose a scheduler, load the demo, then step through execution.</p></div>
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
            burst: Number(data.get('burst'))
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
    $('#demo').disabled = s.processes.length > 0 || s.clock !== 0;
    $('#summary').innerHTML = `<span>Clock<strong>${s.clock}</strong></span><span>Ready<strong>${s.metrics.ready}</strong></span><span>Terminated<strong>${s.metrics.terminated}</strong></span><span>CPU use<strong>${s.metrics.utilization.toFixed(0)}%</strong></span><span>Avg wait<strong>${s.metrics.averageWaiting.toFixed(1)}</strong></span><span class="playstate">${playing?'RUNNING':'PAUSED'}</span>`;
    $('#queue-title').textContent = s.algorithm === 'FCFS' ? 'READY QUEUE / SINGLY LINKED LIST' : 'READY QUEUE / CIRCULAR ARRAY';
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
    $('#cpu').innerHTML = run ? `<small>RUNNING</small><strong style="color:${color(run.pid)}">P${run.pid}</strong><span>${esc(run.name)}</span><progress max="${run.burst}" value="${run.burst-run.remaining}"></progress><small>${run.remaining} ticks remaining${s.algorithm==='RR'?` · q ${s.quantumUsed}/${s.quantum}`:''}</small>` : `<small>CPU AVAILABLE</small><strong>Idle</strong><small>${q.size?'Next process dispatches on the next tick.':'Waiting for a ready process.'}</small>`;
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
