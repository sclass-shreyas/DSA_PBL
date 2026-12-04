"""Real HTTP integration tests; starts/stops its own server on port 18081."""
import json, subprocess, time, urllib.request, urllib.error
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
def run():
    request('/api/reset', {})
    for bad in [{'name':'x','burst':0},{'name':'x','burst':1.5},{'name':'','burst':2},{'name':5,'burst':2},{'name':'x','burst':True},{'name':'x','burst':1001},{'name':'x','burst':2**62},{}]:
        request('/api/processes',bad,400)
    request('/api/processes',raw=b'{',status=400)
    request('/api/tick',raw=b'[]',status=400)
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
    print(f'PASS: {count} HTTP requests; validation, timelines, concurrent state, static serving')
if __name__=='__main__':
    p=subprocess.Popen([str(ROOT/'build/oscope.exe'),'18081',str(ROOT/'frontend')],stdout=subprocess.DEVNULL)
    try:
        for _ in range(100):
            try: urllib.request.urlopen(BASE+'/api/state');break
            except OSError: time.sleep(.1)
        run()
    finally: p.terminate();p.wait()
