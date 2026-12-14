"""Headless Chromium checks against the real bundled UI, with mocked HTTP device endpoints.
Optional dependencies: pip install playwright; Chromium installed or Playwright downloaded browser.
No physical device writes. Run from repo root: python tests/countdown_browser_test.py.
"""
from pathlib import Path
import json,threading,os
from http.server import SimpleHTTPRequestHandler,ThreadingHTTPServer
from playwright.sync_api import sync_playwright
ROOT=Path(__file__).resolve().parents[1]
WWW=ROOT/'source/main/web_server/www'
OUT=ROOT/'docs/preview/web';OUT.mkdir(parents=True,exist_ok=True)
config={'holidays':True,'weekend':True,'items':[{'name':'示例生日','date':'2000-07-22','mode':1,'lead':30},{'name':'示例纪念日','day':9,'mode':2,'lead':7,'category':1},{'name':'发薪日','day':25,'mode':2,'lead':7}]}
calendar={'today':'2026-12-14','holidays':[{'name':n,'date':d} for n,d in zip(['元旦','春节','清明节','劳动节','端午节','中秋节','国庆节'],['2027-01-01','2027-02-05','2027-04-03','2027-05-01','2027-06-09','2027-09-15','2027-10-01'])]}
# Hermetic browser fixture: inline exactly the bundled assets and mock fetch, no network.
import re
html=(WWW/'index.html').read_text()
html=re.sub(r'<script src="/([^"?]+)(?:\?[^" ]*)?"></script>',lambda m:'<script>'+ (WWW/m[1]).read_text().replace('</script','<\\/script')+'</script>',html)
html=html.replace('<link rel="stylesheet" href="/app.css">','<style>'+ (WWW/'app.css').read_text()+'</style>')
mock="""<script>window.__cfg=CONFIG;window.__calendar=CALENDAR;window.fetch=async(url,opt={})=>{let x={};if(url==='/api/countdown?calendar=1')x=__calendar;else if(url==='/api/countdown'){if(opt.method==='POST'){window.__cfg=JSON.parse(opt.body);x={ok:true}}else x=__cfg;}else if(url==='/api/status')x={ok:true,w:480,h:720,format:'otp6-v1',rotation:0,available_screens:1023,active_screen:'countdown',soc:80};else if(url==='/api/sync')x={busy:false,holidays:1797210000,start:315,end:330};else if(url==='/api/palette')x=null;return new Response(JSON.stringify(x),{status:200,headers:{'Content-Type':'application/json'}});};</script>""".replace('CONFIG',json.dumps(config,ensure_ascii=False)).replace('CALENDAR',json.dumps(calendar,ensure_ascii=False))
html=html.replace('<head>','<head>'+mock,1)
with sync_playwright() as p:
        exe=os.environ.get('CHROMIUM_PATH','/usr/bin/chromium');browser=p.chromium.launch(executable_path=exe if Path(exe).exists() else None,args=['--no-sandbox'])
        for w in (375,1280):
            context=browser.new_context(viewport={'width':w,'height':900},color_scheme='dark' if w==375 else 'light');page=context.new_page();errors=[];page.on('pageerror',lambda e:errors.append(str(e)));page.set_content(html,wait_until='load');page.locator('nav button').filter(has_text='倒计时').click();page.locator('.cd-item').first.wait_for();page.wait_for_function("document.querySelectorAll('.cd-preview svg g').length===6")
            assert page.locator('.cd-preview svg').text_content().find('177')>=0
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth'), 'page overflow'
            assert page.locator('.cd-panel').evaluate('(el)=>el.scrollWidth<=el.clientWidth+1'), 'countdown overflow'
            assert page.locator('.cd-item').count()==3
            assert page.locator('.cd-edit').count()==0
            page.locator('.cd-item').first.get_by_role('button',name='编辑',exact=True).click();page.locator('.cd-edit').wait_for()
            assert page.evaluate('document.documentElement.scrollWidth<=innerWidth'), 'expanded edit overflow'
            assert page.locator('.cd-edit button').first.evaluate('(el)=>el.getBoundingClientRect().height>=44')
            page.screenshot(path=str(OUT/f'countdown-{w}.png'),full_page=True)
            page.locator('.cd-edit').locator('input[type=number]').last.fill('365')
            assert '示例生日' in page.locator('.cd-preview svg').text_content()
            page.locator('.cd-item').first.get_by_role('button',name='复制',exact=True).click();assert page.locator('.cd-item').count()==4
            page.locator('.cd-item').nth(1).get_by_role('button',name='删除',exact=True).click();assert page.locator('.cd-item').count()==3
            page.get_by_role('button',name='保存配置',exact=True).click();page.get_by_text('已保存；当前看板将自动刷新。').wait_for()
            assert page.evaluate('__cfg.items[0].lead')==365
            # Reset for next viewport and test another tab.
            page.locator('nav button').filter(has_text='历史今天').click();assert page.locator('section[aria-label="历史上的今天"]').is_visible()
            assert not errors,errors
            print(f'PASS Chromium {w}px: real Vue mount, 6 rows, editing/copy/delete/save, no horizontal overflow, history tab')
            context.close()
        browser.close()

