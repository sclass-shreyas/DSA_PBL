"""Browser acceptance tests against the real C++ server. Requires Python Playwright."""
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
        page.locator('#reset').click();page.locator('#demo').click();page.locator('#speed').select_option('200');page.locator('#play').click();page.wait_for_timeout(650);page.locator('#play').click();page.wait_for_timeout(250);clock=state()['clock'];page.wait_for_timeout(700);assert state()['clock']==clock and clock>=2
        # Capture representative live desktop.
        artifacts=ROOT/'tests/artifacts';artifacts.mkdir(exist_ok=True)
        page.screenshot(path=str(artifacts/'desktop.png'))
        page.locator('#launchers button').filter(has_text='Calculator').click()
        calc=page.locator('[data-app=Calculator]')
        for key in ['7','+','5','=']:calc.get_by_role('button',name=key,exact=True).click()
        expect(calc.locator('.calc-display')).to_have_text('12')
        for key in ['AC','8','÷','0','=']:calc.get_by_role('button',name=key,exact=True).click()
        expect(calc.locator('.calc-display')).to_have_text('Error')
        pid=state()['processes'][-1]['pid']
        calc.get_by_role('button',name='Minimize',exact=True).click();expect(calc).to_be_hidden()
        page.locator('#tasks button').filter(has_text='Calculator').click();expect(calc).to_be_visible()
        calc.get_by_role('button',name='Maximize',exact=True).click();assert calc.bounding_box()['x']==0
        calc.get_by_role('button',name='Maximize',exact=True).click()
        title=calc.locator('.titlebar');box=title.bounding_box();page.mouse.move(box['x']+40,box['y']+15);page.mouse.down();page.mouse.move(-500,-500);page.mouse.up();assert calc.bounding_box()['x']>=0 and calc.bounding_box()['y']>=39
        calc.get_by_role('button',name='Close',exact=True).click();assert next(x for x in state()['processes'] if x['pid']==pid)['state']=='TERMINATED'
        page.locator('#launchers button').filter(has_text='Text Editor').click();editor=page.locator('[data-app=Editor]');editor.locator('textarea').fill('A working text document');editor.get_by_role('button',name='Clear',exact=True).click();expect(editor.locator('textarea')).to_have_value('');editor.get_by_role('button',name='Close',exact=True).click()
        page.locator('#launchers button').filter(has_text='Terminal').click();term=page.locator('[data-app=Terminal]');command=term.locator('input')
        def cmd(text):command.fill(text);command.press('Enter')
        cmd('create Test worker 3');expect(term.locator('pre')).to_contain_text('Created P');worker=state()['processes'][-1]['pid'];cmd('ps');expect(term.locator('pre')).to_contain_text('Test worker');cmd(f'kill {worker}');expect(term.locator('pre')).to_contain_text('Process terminated.');assert state()['processes'][-1]['state']=='TERMINATED';cmd('status');expect(term.locator('pre')).to_contain_text('scheduler=RR');cmd('help');expect(term.locator('pre')).to_contain_text('Application windows');cmd('clear');expect(term.locator('pre')).to_have_text('');term.get_by_role('button',name='Close',exact=True).click()
        page.locator('#launchers button').filter(has_text='File Explorer').click();files=page.locator('[data-app=Files]');expect(files).to_contain_text('not implemented in Phase 1');files.get_by_role('button',name='Close',exact=True).click()
        page.locator('[data-tab=pcbs]').click();page.locator('#pcb-rows tr').first.click();expect(page.locator('#pcb-detail')).to_contain_text('arrival: 0');page.screenshot(path=str(artifacts/'processes.png'))
        page.locator('[data-tab=events]').click();expect(page.locator('#log')).to_contain_text('enqueue');page.locator('[data-tab=live]').click()
        # Reset identity: an old window cannot terminate a reused PID.
        page.locator('#reset').click();page.locator('#launchers button').filter(has_text='Calculator').click();calc=page.locator('[data-app=Calculator]');page.locator('#inspector-shortcut').click();page.locator('#reset').click();page.locator('#demo').click();page.locator('#tasks button').filter(has_text='Calculator').click();calc.get_by_role('button',name='Close',exact=True).click();assert state()['processes'][0]['state']=='READY'
        page.set_viewport_size({'width':1024,'height':768});expect(page.locator('#demo')).to_be_in_viewport();expect(page.locator('#play')).to_be_in_viewport()
        page.set_viewport_size({'width':1366,'height':768})
        page.locator('#reset').click();page.locator('[data-app=Inspector] [aria-label=Minimize]').click();page.locator('#launchers button').filter(has_text='Calculator').click();calc=page.locator('[data-app=Calculator]');page.locator('#inspector-shortcut').click()
        for i in range(4):page.locator('#step').click();expect(page.locator('#clock')).to_have_text(f't = {i+1:04}')
        page.locator('#tasks button').filter(has_text='Calculator').click();expect(calc.locator('.workload')).to_contain_text('TERMINATED')
        for key in ['9','×','3','=']:calc.get_by_role('button',name=key,exact=True).click()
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
    proc=subprocess.Popen([str(ROOT/'build/oscope.exe'),'18082',str(ROOT/'frontend')],stdout=subprocess.DEVNULL)
    try:
        for _ in range(100):
            try:urllib.request.urlopen(BASE+'/api/state');break
            except OSError:time.sleep(.1)
        run()
    finally:proc.terminate();proc.wait()
