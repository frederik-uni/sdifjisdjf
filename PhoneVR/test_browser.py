"""Synthetic end-to-end HTTP test, requires Playwright and Chromium."""
import subprocess, sys, shutil
from pathlib import Path
from playwright.sync_api import sync_playwright
root=Path(__file__).parent
p=subprocess.Popen([sys.executable,str(root/'server.py'),'--port','18765'],stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True)
try:
    sender_url=p.stdout.readline().strip().split('PC/Mac: ')[1].replace('localhost','127.0.0.1'); phone_url=sender_url.replace('role=sender','role=phone')
    with sync_playwright() as pw:
        browser=pw.chromium.launch(executable_path=shutil.which('chromium'),args=['--no-sandbox','--autoplay-policy=no-user-gesture-required'])
        sender=browser.new_page(viewport={'width':1000,'height':650}); phone=browser.new_page(viewport={'width':800,'height':400},device_scale_factor=1)
        errors=[]
        for pg in [sender,phone]:pg.on('pageerror',lambda e: errors.append(str(e)))
        sender.add_init_script('''navigator.mediaDevices.getDisplayMedia=async()=>{const c=document.createElement('canvas');c.width=640;c.height=640;let x=c.getContext('2d');const paint=()=>{x.fillStyle='#ff0000';x.fillRect(0,0,320,640);x.fillStyle='#00ff00';x.fillRect(320,0,320,640)};paint();setInterval(paint,30);return c.captureStream(30)}''')
        sender.goto(sender_url); phone.goto(phone_url)
        assert phone.locator('#info').is_visible() and phone.locator('#streamButton').is_visible()
        phone.locator('#info').click();phone.locator('#gridMode').click();assert phone.locator('#cal').is_visible();phone.locator('#cal').click(position={'x':300,'y':200})
        for k,v in {'x1':80,'x2':320,'y1':70,'y2':310,'x3':500,'x4':720,'y3':80,'y4':300}.items():phone.locator('#'+k).fill(str(v))
        phone.locator('#margin').fill('10');phone.locator('#verify').click()
        pixel='''(a)=>{const c=document.querySelector(a[0]),x=c.getContext('2d');return a[1].map(([i,j])=>Array.from(x.getImageData(i,j,1,1).data))}'''
        points=[[0,0],[75,65],[200,200],[600,200],[400,200]]
        pix=phone.evaluate(pixel,['#cal',points]);assert pix[0]==[0,0,0,255] and max(pix[1][:3])>0 and max(pix[2][:3])>0 and pix[4]==[0,0,0,255],pix
        phone.locator('#cal').click(position={'x':300,'y':200});phone.locator('#save').click();sender.wait_for_function("!document.querySelector('#downloadPlan').disabled")
        phone.locator('#infoPage [data-home]').click();phone.locator('#streamButton').click();phone.locator('#transport').click();sender.locator('#start').click()
        phone.wait_for_function("document.querySelector('#phoneStatus').textContent.startsWith('HTTP fallback ·')",timeout=20000)
        sender.wait_for_function("document.querySelector('#out').width===800 && document.querySelector('#out').height===400")
        pix=sender.evaluate(pixel,['#out',points]);assert pix==[[0,0,0,255],[0,0,0,255],[255,0,0,255],[0,255,0,255],[0,0,0,255]],pix
        pix=phone.evaluate(pixel,['#jpeg',points]);assert max(pix[0][:3])<20 and pix[2][0]>180 and pix[3][1]>180,pix
        phone.locator('#stats').click();assert phone.locator('#diagnostics').is_visible();phone.locator('#hide').click();assert not phone.locator('#streamControls').is_visible();sender.locator('#stop').click();phone.wait_for_function("document.querySelector('#phoneStatus').textContent.includes('Waiting for computer')",timeout=10000)
        assert not errors,errors
        print('PASS: two-button home, exact range editor, +10 px verification, sender plan, HTTP streaming, eye mapping, black exterior, diagnostics, stop')
        browser.close()
finally:
    p.terminate();p.wait(timeout=5)
