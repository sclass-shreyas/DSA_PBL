"""Real HTTP integration tests; starts/stops its own server on port 18081."""
import json, os, subprocess, time, urllib.request, urllib.error
from pathlib import Path
ROOT = Path(__file__).resolve().parents[1]
BASE = 'http://127.0.0.1:18081'
count = 0
def request(path, data=None, status=200, raw=None, headers=None):
    global count
    payload = raw if raw is not None else (json.dumps(data).encode() if data is not None else None)
    req = urllib.request.Request(BASE + path, data=payload, headers=headers or {'Content-Type': 'application/json'})
    try: res = urllib.request.urlopen(req)
    except urllib.error.HTTPError as e: res = e
    assert res.status == status, (path, res.status, res.read())
    count += 1
    return json.load(res)
def assert_trace(state):
    for event in state['events']:
        assert 1 <= event['line'] <= len(state['code']), (event, len(state['code']))
    if state['events']:
        latest=state['events'][-1]
        assert state['activeLine']==latest['line'] and state['activeEvent']==latest['kind']
def run():
    request('/api/reset', {})
    seeded=request('/api/fs/list',{'path':'/'})['entries']
    assert any(x['name']=='Shared Notes.txt' and x['type']=='text' and 'Readers-Writers' in x['content'] for x in seeded)
    for bad in [{'name':'x','burst':0},{'name':'x','burst':1.5},{'name':'','burst':2},{'name':5,'burst':2},{'name':'x','burst':True},{'name':'x','burst':1001},{'name':'x','burst':2**62},{}]:
        request('/api/processes',bad,400)
    request('/api/processes',raw=b'{',status=400)
    request('/api/tick',raw=b'[]',status=400)
    for malformed in (b'{"name":"first","name":"second","burst":2}', b'{"burst":2} trailing', b'{"burst":01}', b'{"name":"\\uD800","burst":2}'):
        request('/api/processes',raw=malformed,status=400)
    request('/api/tick',{},403,headers={'Content-Type':'application/json','Origin':'http://example.com'})
    request('/api/tick',raw=b'{}',status=400,headers={'Content-Type':'text/plain'})
    request('/api/config',{'algorithm':'SJF','quantum':2},400)
    request('/api/config',{'algorithm':'RR','quantum':0},400)
    request('/api/kill',{'pid':999},404)
    for algorithm,expected in [('FCFS',[101]*5+[102]*3+[103]*4),('RR',[101,101,102,102,103,103,101,101,102,103,103,101])]:
        request('/api/reset',{})
        request('/api/config',{'algorithm':algorithm,'quantum':2})
        s=request('/api/demo',{}); assert s['clock']==0 and s['queue']['order']==[101,102,103]
        request('/api/demo',{},409)
        request('/api/config',{'algorithm':'FCFS','quantum':2},409)
        for _ in range(12): s=request('/api/tick',{})
        assert [h['pid'] for h in s['history']]==expected
        assert s['metrics']['terminated']==3
    for algorithm, priorities, expected in [('LIFO',[5,5,5],[103,102,101]),('PRIORITY',[8,1,1],[102,103,101])]:
        request('/api/reset',{});request('/api/config',{'algorithm':algorithm,'quantum':2})
        for i,priority in enumerate(priorities):
            s=request('/api/processes',{'name':f'{algorithm} {i}','burst':1,'priority':priority},201)
            if algorithm=='PRIORITY' and i==1:assert s['queue']['swaps']==[[1,0]]
        s=request('/api/tick',{})
        assert s['history'][-1]['pid']==expected[0]
        for _ in range(2):s=request('/api/tick',{})
        assert [x['pid'] for x in s['history']]==expected
        if algorithm=='LIFO':assert s['queue']['stack']==[]
        else:assert s['queue']['heap']==[]
    request('/api/reset',{})
    request('/api/processes',{'name':'<script>test</script>','burst':3},201)
    request('/api/processes',{'name':'ready','burst':3},201)
    request('/api/tick',{})
    request('/api/kill',{'pid':102}); s=request('/api/kill',{'pid':101})
    assert s['queue']['size']==0 and s['running']==-1
    request('/api/kill',{'pid':101},409)
    # Concurrent mutations must serialize without losing processes or ticks.
    from concurrent.futures import ThreadPoolExecutor
    request('/api/reset',{})
    with ThreadPoolExecutor(max_workers=8) as pool:
        list(pool.map(lambda i:request('/api/processes',{'name':f'worker {i}','burst':2},201), range(20)))
        list(pool.map(lambda _:request('/api/tick',{}), range(40)))
    s=request('/api/state');assert s['clock']==40 and s['metrics']['terminated']==20
    assert len({p['pid'] for p in s['processes']})==20
    # Exercise the actual custom queues through their exposed internals.
    request('/api/reset',{})
    # File-backed Editors share readers, serialize writers, and isolate paths.
    request('/api/fs/create',{'path':'/','name':'Lock demo.txt','type':'text'})
    request('/api/fs/save',{'path':'/','name':'Lock demo.txt','content':'editable text'})
    request('/api/file-lock/reset',{'policy':'writer_preference'})
    ed1=request('/api/processes',{'name':'Text Editor: Lock demo.txt','burst':1000},201)['processes'][-1]['pid']
    ed2=request('/api/processes',{'name':'Text Editor: Lock demo.txt','burst':1000},201)['processes'][-1]['pid']
    ed3=request('/api/processes',{'name':'Text Editor: Lock demo.txt','burst':1000},201)['processes'][-1]['pid']
    s=request('/api/file-lock/request',{'pid':ed1,'path':'/Lock demo.txt','role':'reader'})
    assert s['actors'][0]['state']=='READING'
    s=request('/api/file-lock/request',{'pid':ed2,'path':'/Lock demo.txt','role':'reader'})
    assert [a['state'] for a in s['actors']]==['READING','READING']
    s=request('/api/file-lock/request',{'pid':ed3,'path':'/Lock demo.txt','role':'writer'})
    assert s['actors'][-1]['state']=='WAITING' and s['waiting']==1
    s=request('/api/file-lock/release',{'pid':ed1})
    assert s['actors'][-1]['state']=='WAITING'
    s=request('/api/file-lock/release',{'pid':ed2})
    assert next(a for a in s['actors'] if a['pid']==ed3)['state']=='WRITING'
    s=request('/api/kill',{'pid':ed3})
    assert s['running'] != ed3
    assert request('/api/file-lock/state',{})['actors']==[]
    request('/api/file-lock/request',{'pid':ed1,'path':'/missing.txt','role':'reader'},400)
    request('/api/file-lock/request',{'pid':9999,'path':'/Lock demo.txt','role':'reader'},400)
    # Different virtual files have independent lock domains.
    s=request('/api/file-lock/request',{'pid':ed1,'path':'/Lock demo.txt','role':'writer'})
    assert next(a for a in s['actors'] if a['pid']==ed1)['state']=='WRITING'
    s=request('/api/file-lock/request',{'pid':ed2,'path':'/Shared Notes.txt','role':'writer'})
    assert next(a for a in s['actors'] if a['pid']==ed2)['state']=='WRITING'
    ed4=request('/api/processes',{'name':'Text Editor: Lock demo.txt','burst':1000},201)['processes'][-1]['pid']
    s=request('/api/file-lock/reset',{'policy':'writer_preference'})
    request('/api/file-lock/request',{'pid':ed1,'path':'/Lock demo.txt','role':'reader'})
    request('/api/file-lock/request',{'pid':ed2,'path':'/Lock demo.txt','role':'writer'})
    s=request('/api/file-lock/request',{'pid':ed4,'path':'/Lock demo.txt','role':'reader'})
    assert next(a for a in s['actors'] if a['pid']==ed4)['state']=='WAITING'
    request('/api/file-lock/reset',{'policy':'reader_preference'})
    request('/api/file-lock/request',{'pid':ed1,'path':'/Lock demo.txt','role':'reader'})
    request('/api/file-lock/request',{'pid':ed2,'path':'/Lock demo.txt','role':'writer'})
    s=request('/api/file-lock/request',{'pid':ed4,'path':'/Lock demo.txt','role':'reader'})
    assert next(a for a in s['actors'] if a['pid']==ed4)['state']=='READING'
    request('/api/file-lock/reset',{'policy':'reader_preference'})
    request('/api/kill',{'pid':ed1});request('/api/kill',{'pid':ed2});request('/api/kill',{'pid':ed4})
    request('/api/reset',{})
    request('/api/config',{'algorithm':'RR','quantum':1})
    for i in range(8): s=request('/api/processes',{'name':f'Ring {i}','burst':5},201)
    assert s['queue']['capacity']==8 and s['queue']['front']==s['queue']['rear']==0
    s=request('/api/tick',{})
    assert s['queue']['front']==s['queue']['rear']==1
    assert s['queue']['slots'][0]==101 and s['queue']['order']==list(range(102,109))+[101]
    s=request('/api/kill',{'pid':105})
    assert s['queue']['order']==[102,103,104,106,107,108,101] and s['queue']['slots'][0]==-1
    request('/api/processes',{'name':'Fills ring','burst':2},201)
    s=request('/api/processes',{'name':'Grows ring','burst':2},201)
    assert s['queue']['capacity']==16 and s['queue']['size']==9
    assert s['queue']['order']==[102,103,104,106,107,108,101,109,110]
    for pid in list(s['queue']['order']): s=request('/api/kill',{'pid':pid})
    assert s['queue']['size']==0 and all(x==-1 for x in s['queue']['slots'])
    s=request('/api/tick',{});assert s['history'][-1]['pid']==-1
    request('/api/reset',{});request('/api/config',{'algorithm':'FCFS','quantum':2})
    for i in range(3):request('/api/processes',{'name':f'Linked {i}','burst':3},201)
    s=request('/api/kill',{'pid':102});assert s['queue']['order']==[101,103]
    s=request('/api/kill',{'pid':103});assert s['queue']['front']==s['queue']['rear']==101
    s=request('/api/kill',{'pid':101});assert s['queue']['front']==s['queue']['rear']==-1
    request('/api/reset',{})
    request('/api/processes',{'name':'First','burst':3},201);request('/api/tick',{})
    request('/api/processes',{'name':'Late','burst':1},201)
    for _ in range(3):s=request('/api/tick',{})
    assert s['processes'][1]['arrival']==1 and s['processes'][1]['first']==3 and s['processes'][1]['waiting']==2
    for _ in range(10):
        s=request('/api/reset',{});assert s['clock']==0 and not s['processes'] and s['queue']['size']==0
    html=urllib.request.urlopen(BASE+'/').read().decode();assert 'OScope' in html
    # Simulated filesystem: isolated in-memory namespace, no host paths.
    request('/api/fs/create',{'path':'/','name':'Documents','type':'folder'})
    request('/api/fs/create',{'path':'/Documents','name':'notes.txt','type':'text'})
    request('/api/fs/create',{'path':'/Documents','name':'notes.txt','type':'text'},409)
    request('/api/fs/create',{'path':'/Documents','name':'../outside','type':'text'},400)
    request('/api/fs/save',{'path':'/Documents','name':'notes.txt','content':'hello\nOScope'})
    listing=request('/api/fs/list',{'path':'/Documents'})
    assert listing['entries'][0]['content']=='hello\nOScope' and listing['used']>=12
    assert request('/api/fs/search',{'query':'NOTES'})['results'][0]['name']=='notes.txt'
    request('/api/fs/rename',{'path':'/Documents','name':'notes.txt','newName':'renamed.txt'})
    request('/api/fs/delete',{'path':'/Documents','name':'renamed.txt'})
    assert request('/api/fs/list',{'path':'/Documents'})['entries']==[]
    # Deterministic concurrency simulators return source-line instrumentation.
    request('/api/concurrency/rw/reset',{'policy':'writer_preference'})
    request('/api/concurrency/rw/start',{'role':'reader'});request('/api/concurrency/rw/start',{'role':'reader'});request('/api/concurrency/rw/start',{'role':'writer'})
    s=request('/api/concurrency/rw/step',{});assert_trace(s);assert s['writerActive'] and not s['mutexHeld'] and s['readerMutex']=='UNLOCKED' and s['semaphore']=='WRITE_LOCK' and s['activeReaders']==0 and s['activeLine']==13 and s['activeEvent']=='critical_section'
    assert s['events'][-1]['kind']=='critical_section' and s['events'][-1]['line']==s['activeLine'] and 'write_section' in s['code'][s['activeLine']-1]
    assert any(e['kind']=='lock_acquire' and e['line']==12 for e in s['events']) and any(e['kind']=='wait' and e['line']==2 for e in s['events'])
    for _ in range(3):s=request('/api/concurrency/rw/step',{})
    assert not s['writerActive'] and s['completedWrites']==1
    s=request('/api/concurrency/rw/step',{});assert_trace(s);assert s['activeReaders']==2 and not s['writerActive'] and s['activeLine']==9 and s['activeEvent']=='critical_section'
    assert s['events'][-1]['line']==s['activeLine'] and 'read_section' in s['code'][s['activeLine']-1]
    assert all(any(e['kind']==kind and e['line']==line for e in s['events']) for kind,line in [('mutex_acquire',5),('mutex_release',7),('lock_acquire',8)])
    request('/api/concurrency/rw/reset',{'policy':'reader_preference'})
    request('/api/concurrency/rw/start',{'role':'reader'});request('/api/concurrency/rw/start',{'role':'writer'});s=request('/api/concurrency/rw/step',{})
    assert s['activeReaders']==1 and not s['writerActive'] and s['code'][19].find('readerPreference')>=0
    request('/api/concurrency/dp/reset',{'strategy':'naive'});request('/api/concurrency/dp/start',{'all':True});request('/api/concurrency/dp/step',{})
    s=request('/api/concurrency/dp/state',{});assert any(e['kind']=='lock_acquire' and e['line']==6 for e in s['events']) and any(e['kind']=='wait' and e['line']==11 for e in s['events'])
    s=request('/api/concurrency/dp/step',{});assert_trace(s);assert s['deadlock'] and all(p['state']=='HUNGRY' for p in s['philosophers']) and len(s['waitEdges'])==5 and s['activeLine']==13 and s['activeEvent']=='deadlock'
    assert s['events'][-1]['kind']=='deadlock' and s['events'][-1]['line']==s['activeLine'] and 'wait_for_cycle' in s['code'][s['activeLine']-1]
    request('/api/concurrency/dp/reset',{'strategy':'resource_order'});request('/api/concurrency/dp/start',{'all':True})
    for _ in range(30):s=request('/api/concurrency/dp/step',{});assert not s['deadlock']
    assert_trace(s);assert s['completedMeals']>0 and len(s['code'])>10 and any(e['kind']=='lock_acquire' and e['line']==8 for e in s['events']) and any(e['kind']=='critical_section' and e['line']==10 for e in s['events']) and any(e['kind']=='lock_release' and e['line']==2 for e in s['events'])
    assert all('line' in event and 'kind' in event for event in s['events'])
    # The desktop guide binds locks to the actual Editor process PID.
    request('/api/reset',{})
    s=request('/api/guide/reset',{});assert s['activeReaders']==0 and not s['writerActive']
    editors=[request('/api/processes',{'name':'Text Editor','burst':1000},201)['processes'][-1]['pid'] for _ in range(3)]
    s=request('/api/concurrency/rw/request',{'role':'reader','pid':editors[0]});assert s['readers'][-1]['id']==editors[0] and s['activeReaders']==1
    s=request('/api/concurrency/rw/request',{'role':'reader','pid':editors[1]});assert s['activeReaders']==2 and not s['writerActive']
    s=request('/api/concurrency/rw/request',{'role':'writer','pid':editors[2]});assert s['writers'][-1]['state']=='WAITING' and s['waitingWriters']==[editors[2]]
    s=request('/api/concurrency/rw/release',{'role':'reader','pid':editors[0]});assert s['activeReaders']==1 and s['writers'][-1]['state']=='WAITING'
    s=request('/api/concurrency/rw/release',{'role':'reader','pid':editors[1]});assert s['activeReaders']==0 and s['writerActive']
    request('/api/fs/save',{'path':'/','name':'Shared Notes.txt','content':'written under exclusive lock'})
    s=request('/api/concurrency/rw/release',{'role':'writer','pid':editors[2]});assert not s['writerActive'] and s['semaphore']=='UNLOCKED'
    saved=next(x for x in request('/api/fs/list',{'path':'/'})['entries'] if x['name']=='Shared Notes.txt')
    assert saved['name']=='Shared Notes.txt' and saved['content']=='written under exclusive lock'
    print(f'PASS: {count} HTTP requests; validation, timelines, concurrent state, static serving')
if __name__=='__main__':
    configured=os.environ.get('OSCOPE_SERVER_PATH')
    candidates=[Path(configured)] if configured else list((ROOT/'build').glob('oscope*.exe'))
    if not candidates: raise SystemExit(f'No C server executable found in {ROOT / "build"}; run build.ps1 first')
    server=max(candidates,key=lambda item:item.stat().st_mtime)
    p=subprocess.Popen([str(server),'18081',str(ROOT/'frontend')],stdout=subprocess.DEVNULL)
    try:
        for _ in range(100):
            try: urllib.request.urlopen(BASE+'/api/state');break
            except OSError: time.sleep(.1)
        run()
    finally: p.terminate();p.wait()
