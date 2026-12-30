"""Browser acceptance tests against the C server. Requires Python Playwright."""
from pathlib import Path
import subprocess,time,urllib.request,json
from playwright.sync_api import sync_playwright,expect
ROOT=Path(__file__).resolve().parents[1]
BASE='http://127.0.0.1:18082'
def state(): return json.load(urllib.request.urlopen(BASE+'/api/state'))
def run():
    with sync_playwright() as p:
        browser=p.chromium.launch()
        page=browser.new_page(viewport={'width':1366,'height':768},device_scale_factor=1)
        errors=[];page.on('pageerror',lambda e:errors.append(str(e)))
        page.goto(BASE);expect(page.locator('#connection')).to_have_text('Engine connected')
        expect(page.locator('#summary')).to_contain_text('PAUSED')
        assert len(state()['processes'])==0
        page.locator('#demo').click();expect(page.locator('#summary')).to_contain_text('Ready3')
        page.wait_for_timeout(800);assert state()['clock']==0
        page.locator('#step').click();expect(page.locator('#clock')).to_have_text('t = 0001')
        for _ in range(11):page.locator('#step').click();page.wait_for_function('!document.querySelector("#step").disabled');page.wait_for_timeout(50)
        expect(page.locator('#clock')).to_have_text('t = 0012')
        assert [h['pid'] for h in state()['history']]==[101]*5+[102]*3+[103]*4
        page.locator('#reset').click();page.locator('#algorithm').select_option('RR');page.locator('#demo').click()
        expect(page.locator('#queue-caption')).to_contain_text('size: 3/8')
        for i in range(12):page.locator('#step').click();expect(page.locator('#clock')).to_have_text(f't = {i+1:04}')
        assert [h['pid'] for h in state()['history']]==[101,101,102,102,103,103,101,101,102,103,103,101]
        page.locator('#reset').click();page.locator('#algorithm').select_option('LIFO')
        for name in ['A','B','C']:
            page.locator('#create input[name=name]').fill(name);page.locator('#create input[name=burst]').fill('2');page.locator('#create button.primary').click()
        expect(page.locator('.stack-view')).to_contain_text('P103');expect(page.locator('.stack-view .top-node')).to_have_text('P103')
        page.locator('#step').click();expect(page.locator('#cpu')).to_contain_text('P103')
        page.locator('#reset').click();page.locator('#algorithm').select_option('PRIORITY')
        for name,priority in [('low','8'),('first','1'),('tie','1')]:
            page.locator('#create input[name=name]').fill(name);page.locator('#create input[name=burst]').fill('2');page.locator('#create input[name=priority]').fill(priority);page.locator('#create button.primary').click()
        expect(page.locator('.heap-svg-node.heap-root')).to_contain_text('P102');expect(page.locator('.heap-array')).to_contain_text('p1');expect(page.locator('line.heap-edge')).to_have_count(2)
        page.locator('#step').click();expect(page.locator('#cpu')).to_contain_text('priority 1');expect(page.locator('line.heap-edge')).to_have_count(1)
        page.locator('#reset').click();page.locator('#algorithm').select_option('RR');page.locator('#demo').click()
        page.locator('#reset').click();page.locator('#demo').click();page.locator('#speed').select_option('200');page.locator('#play').click();page.wait_for_timeout(650);page.locator('#play').click();page.wait_for_timeout(250);clock=state()['clock'];page.wait_for_timeout(700);assert state()['clock']==clock and clock>=2
        # Capture representative live desktop.
        artifacts=ROOT/'test-results';artifacts.mkdir(parents=True,exist_ok=True)
        page.screenshot(path=str(artifacts/'desktop.png'))
        page.locator('#launchers button').filter(has_text='Calculator').click()
        calc=page.locator('[data-app=Calculator]')
        for key in ['7','+','5','=']:calc.get_by_role('button',name=key,exact=True).click()
        expect(calc.locator('.calc-display')).to_have_text('12')
        for key in ['AC','8','\u00f7','0','=']:calc.get_by_role('button',name=key,exact=True).click()
        expect(calc.locator('.calc-display')).to_have_text('Error')
        pid=state()['processes'][-1]['pid']
        calc.get_by_role('button',name='Minimize',exact=True).click();expect(calc).to_be_hidden()
        page.locator('#tasks button').filter(has_text='Calculator').click();expect(calc).to_be_visible()
        calc.get_by_role('button',name='Maximize',exact=True).click();assert calc.bounding_box()['x']==0
        calc.get_by_role('button',name='Maximize',exact=True).click()
        title=calc.locator('.titlebar');box=title.bounding_box();page.mouse.move(box['x']+40,box['y']+15);page.mouse.down();page.mouse.move(-500,-500);page.mouse.up();assert calc.bounding_box()['x']>=0 and calc.bounding_box()['y']>=39
        calc.get_by_role('button',name='Close',exact=True).click();assert next(x for x in state()['processes'] if x['pid']==pid)['state']=='TERMINATED'
        page.locator('#launchers button').filter(has_text='OScope Guide').click();guide=page.locator('.guide-window');expect(guide.locator('.guide-step')).to_contain_text('Open a text file');expect(guide.locator('.guide-graph svg')).to_have_count(1);expect(guide.locator('.guide-actor')).to_have_count(0)
        guide.get_by_role('button',name='Open two Editors on same file').click();editors=page.locator('[data-app=Editor]');expect(editors).to_have_count(2)
        task_editors=page.locator('#tasks button').filter(has_text='Text Editor');task_editors.nth(0).click();editors.nth(0).get_by_role('button',name='Open in read mode').click();task_editors.nth(1).click();editors.nth(1).get_by_role('button',name='Open in read mode').click();expect(guide.locator('.guide-semaphores')).to_contain_text('Active locks 2');expect(guide.locator('.graph-edge.allocation')).to_have_count(2);expect(guide.locator('.guide-actor')).to_have_count(2)
        page.locator('#tasks button').filter(has_text='OScope Guide').click();guide.get_by_role('button',name='Open Shared Notes.txt').click();writer=page.locator('[data-app=Editor]').nth(2);task_editors.nth(2).click();writer.get_by_role('button',name='Open in write mode').click();expect(writer.locator('.editor-access small')).to_contain_text('Waiting for writer access');expect(guide.locator('.guide-actors')).to_contain_text('WAITING');expect(guide.locator('.graph-edge.request')).to_have_count(1)
        task_editors.nth(0).click();editors.nth(0).get_by_role('button',name='Release access').click();expect(guide.locator('.guide-semaphores')).to_contain_text('Active locks 1');task_editors.nth(1).click();editors.nth(1).get_by_role('button',name='Release access').click();expect(writer.locator('.editor-access small')).to_contain_text('writer access active');expect(guide.locator('.graph-edge.allocation')).to_have_count(1);expect(guide.locator('.graph-edge.request')).to_have_count(0)
        task_editors.nth(2).click();writer.locator('textarea').fill('Written while holding the exclusive lock.');writer.get_by_role('button',name='Save').click();expect(writer.locator('textarea')).to_have_value('Written while holding the exclusive lock.');writer.get_by_role('button',name='Release access').click();expect(guide.locator('.guide-semaphores')).to_contain_text('Active locks 0')
        # The Editor launcher starts untitled; File Explorer creates and opens a real VFS file.
        page.locator('#launchers button').filter(has_text='Text Editor').click();untitled=page.locator('[data-app=Editor]').last
        expect(untitled.locator('.editor-access strong')).to_have_text('Untitled document');expect(untitled.get_by_role('button',name='Open in read mode')).to_have_count(0)
        untitled.get_by_role('button',name='Open or create a file').click();files=page.locator('[data-app=Files]').last
        page.once('dialog',lambda dialog:dialog.accept('My Draft.txt'));files.get_by_role('button',name='New text file').click()
        expect(files.locator('[data-fsname="My Draft.txt"]')).to_be_visible();files.locator('[data-fsname="My Draft.txt"]').click();files.get_by_role('button',name='Open in Text Editor').click()
        custom=page.locator('[data-app=Editor]').last;custom.get_by_role('button',name='Open in write mode').click();custom.locator('textarea').fill('My own text');page.locator('#tasks button').filter(has_text='OScope Guide').click();page.wait_for_timeout(1900);expect(custom.locator('textarea')).to_have_value('My own text');page.locator('[data-app=Guide]').get_by_role('button',name='Close',exact=True).click();page.locator('#tasks button').filter(has_text='Text Editor').last.click();custom.get_by_role('button',name='Save').click();expect(custom.locator('textarea')).to_have_value('My own text');assert not custom.locator('textarea').evaluate('(e)=>e.readOnly');saved=page.evaluate("async () => (await (await fetch('/api/fs/list',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({path:'/'})})).json()).entries.find(x=>x.name==='My Draft.txt').content");assert saved=='My own text',saved
        custom.get_by_role('button',name='Close',exact=True).click();expect(files.locator('[data-fsname="My Draft.txt"]')).to_be_visible();expect(files.locator('[data-fsname="Shared Notes.txt"]')).to_be_visible()
        page.locator('#launchers button').filter(has_text='Terminal').click();term=page.locator('[data-app=Terminal]');command=term.locator('input')
        def cmd(text):command.fill(text);command.press('Enter')
        cmd('create Test worker 3');expect(term.locator('pre')).to_contain_text('Created P');worker=state()['processes'][-1]['pid'];cmd('ps');expect(term.locator('pre')).to_contain_text('Test worker');cmd(f'kill {worker}');expect(term.locator('pre')).to_contain_text('Process terminated.');assert state()['processes'][-1]['state']=='TERMINATED';cmd('status');expect(term.locator('pre')).to_contain_text('scheduler=RR');cmd('help');expect(term.locator('pre')).to_contain_text('Application windows');cmd('clear');expect(term.locator('pre')).to_have_text('');term.get_by_role('button',name='Close',exact=True).click()
        expect(files.locator('.fs-explorer')).to_be_visible()
        files.get_by_role('button', name='Close', exact=True).click()
        expect(page.locator('#launchers')).to_have_css('overflow-y','auto')
        page.locator('#tasks button').filter(has_text='Kernel Inspector').click();page.locator('[data-tab=pcbs]').click();page.locator('#pcb-rows tr').first.click();expect(page.locator('#pcb-detail')).to_contain_text('arrival: 0');page.screenshot(path=str(artifacts/'processes.png'))
        page.locator('[data-tab=events]').click();expect(page.locator('#log')).to_contain_text('enqueue');page.locator('[data-tab=live]').click()
        # Reset identity: an old window cannot terminate a reused PID.
        page.locator('#reset').click();page.locator('#launchers button').filter(has_text='Calculator').click();calc=page.locator('[data-app=Calculator]');page.locator('#inspector-shortcut').click();page.locator('#reset').click();page.locator('#demo').click();page.locator('#tasks button').filter(has_text='Calculator').click();calc.get_by_role('button',name='Close',exact=True).click();assert state()['processes'][0]['state']=='READY'
        page.set_viewport_size({'width':1024,'height':768});expect(page.locator('#demo')).to_be_in_viewport();expect(page.locator('#play')).to_be_in_viewport()
        page.set_viewport_size({'width':1366,'height':768})
        page.locator('#reset').click();page.locator('[data-app=Inspector] [aria-label=Minimize]').click();page.locator('#launchers button').filter(has_text='Calculator').click();calc=page.locator('[data-app=Calculator]');page.locator('#inspector-shortcut').click()
        for i in range(4):page.locator('#step').click();expect(page.locator('#clock')).to_have_text(f't = {i+1:04}')
        page.locator('#tasks button').filter(has_text='Calculator').click();expect(calc.locator('.workload')).to_contain_text('TERMINATED')
        for key in ['9','\u00d7','3','=']:calc.get_by_role('button',name=key,exact=True).click()
        expect(calc.locator('.calc-display')).to_have_text('27');assert state()['clock']==4
        calc.get_by_role('button',name='Close',exact=True).click()
        page.locator('#create input[name=name]').fill('<b>Safe name</b>');page.locator('#create input[name=burst]').fill('2');page.locator('#create button[type=submit], #create button.primary').click()
        page.locator('[data-tab=pcbs]').click();expect(page.locator('#pcb-rows')).to_contain_text('<b>Safe name</b>');assert page.locator('#pcb-rows b').count()==0
        page.locator('#pcb-rows button').last.click();expect(page.locator('#pcb-rows')).to_contain_text('killed')
        page.locator('[data-tab=live]').click();page.locator('#reset').click();page.locator('#algorithm').select_option('RR');page.locator('#demo').click()
        for i in range(3):page.locator('#step').click();expect(page.locator('#clock')).to_have_text(f't = {i+1:04}')
        page.reload();expect(page.locator('#clock')).to_have_text('t = 0003');expect(page.locator('#setup-hint')).to_be_in_viewport();page.screenshot(path=str(artifacts/'desktop.png'))
        assert not errors,errors
        browser.close();print('PASS: browser FCFS/RR, pause/step/play, queue state, calculator, editor, terminal, PCB/log, window controls, reset identity, laptop layout; no JS errors')
if __name__=='__main__':
    candidates=list((ROOT/'build').glob('oscope*.exe'))
    if not candidates: raise SystemExit('No C server executable found; run build.ps1 first')
    server=max(candidates,key=lambda item:item.stat().st_mtime)
    proc=subprocess.Popen([str(server),'18082',str(ROOT/'frontend')],stdout=subprocess.DEVNULL)
    try:
        for _ in range(100):
            try:urllib.request.urlopen(BASE+'/api/state');break
            except OSError:time.sleep(.1)
        run()
    finally:proc.terminate();proc.wait()
