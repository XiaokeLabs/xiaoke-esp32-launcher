import { createRequire } from 'node:module';
import { spawn } from 'node:child_process';
import { createInterface } from 'node:readline';
import http from 'node:http';
import fs from 'node:fs';
import path from 'node:path';
import assert from 'node:assert/strict';
const root=path.resolve(import.meta.dirname,'../..');
const require=createRequire(import.meta.url);
const {chromium,expect}=require(process.env.XIAOKE_PLAYWRIGHT_MODULE||'@playwright/test');
const out=path.join(root,'.cache/wifi-portal');
const backend=spawn(path.join(out,'backend'),[],{stdio:['pipe','pipe','inherit']});
const pending=[];
createInterface({input:backend.stdout}).on('line',line=>{const next=pending.shift();if(next)next(JSON.parse(line));});
const call=(uri,body='',headers={})=>new Promise(resolve=>{pending.push(resolve);backend.stdin.write(JSON.stringify({uri,body,...headers})+'\n');});
const server=http.createServer(async(req,res)=>{
 const u=new URL(req.url,'http://localhost');
 if(u.pathname==='/'||u.pathname==='/done.html'){
  res.writeHead(200,{'Content-Type':'text/html; charset=utf-8','Content-Encoding':'gzip'});
  res.end(fs.readFileSync(path.join(root,'main/network/wifi_portal',u.pathname==='/'?'wifi_configuration.html.gz':'wifi_configuration_done.html.gz')));return;
 }
 let body='';for await(const chunk of req)body+=chunk;
 const response=await call(req.url,body,{origin:req.headers.origin?'http://192.168.4.1':'',referer:req.headers.referer?'http://192.168.4.1/':''});
 res.writeHead(response.status,response.headers);res.end(response.body);
});
await new Promise(resolve=>server.listen(0,'127.0.0.1',resolve));
const base='http://127.0.0.1:'+server.address().port;
const browser=await chromium.launch({channel:'chrome',headless:true});
const results=[];
const domStates=[];
async function recordDOM(page,id){
 const elements=await page.evaluate(()=>{
  const pathFor=element=>{
   if(element.id)return '#'+CSS.escape(element.id);
   const parent=element.parentElement;
   if(!parent)return element.localName;
   const index=1+Array.from(parent.children).indexOf(element);
   return pathFor(parent)+' > '+element.localName+':nth-child('+index+')';
  };
  return [...document.querySelectorAll('body *')]
   .filter(element=>!element.closest('script,style,template,noscript'))
   .map(element=>({
    selector:pathFor(element),tag:element.localName,
    visible:element.checkVisibility({checkOpacity:true,checkVisibilityCSS:true}),
    name:element.getAttribute('aria-label')||element.getAttribute('aria-labelledby')||'',
    type:element.getAttribute('type')||'',text:element.childElementCount?'':(element.textContent||'').trim(),
   }));
 });
 domStates.push({id,elements});
}
const state=async()=>JSON.parse((await call('/__state')).body);
async function scenario(name,run){try{await run();results.push({name,passed:true});console.log('PASS '+name);}catch(error){results.push({name,passed:false,error:error.message});throw error;}}
try{
 const context=await browser.newContext({viewport:{width:390,height:844}});const p=await context.newPage();
 await call('/__reset');await p.goto(base+'/?lang=en-US');
 const languages=await p.locator('#language option').evaluateAll(nodes=>nodes.map(n=>n.value));await context.close();
 for(const lang of languages)await scenario('UPSTREAM-LANGUAGE '+lang,async()=>{
  await call('/__reset');const c=await browser.newContext({viewport:{width:lang==='zh-CN'?320:390,height:844},locale:'en-US'});const page=await c.newPage();
  const errors=[];page.on('pageerror',e=>errors.push(e.message));
  await page.goto(base+'/?lang='+lang);await expect(page.locator('#language')).toHaveValue(lang);
  await expect(page.locator('.app-header')).toHaveCSS('height','52px');
  await expect(page.locator('#ap_list a').filter({hasText:'Test Wi-Fi'})).toBeVisible();
  assert.equal(await page.locator('#ssid').getAttribute('readonly'),'');
  if(lang==='zh-CN')await recordDOM(page,'C04');
  if(lang==='zh-CN'){
   const tabs=page.locator('.tabs button');
   await expect(page.locator('#wifi-tab')).toHaveCSS('padding-block-start','14px');
   await expect(page.locator('#wifi-tab form > p:last-child')).toHaveCSS('margin-bottom','0px');
   await expect(tabs.first()).toHaveCSS('height','32px');
   await expect(page.locator('#button')).toHaveCSS('height','44px');
   await tabs.nth(1).press('Enter');
   await expect(tabs.nth(1)).toHaveAttribute('aria-pressed','true');
   assert.equal(await page.evaluate(()=>document.documentElement.scrollWidth),320);
  }else await page.locator('.tab').nth(1).click();
  await expect(page.locator('#advanced-tab')).toBeVisible();await expect(page.locator('#sleep_config_row')).toBeVisible();await expect(page.locator('#ota_url_row')).toHaveCount(0);
  if(lang==='zh-CN')await recordDOM(page,'C05');
  await page.locator('#max_tx_power').selectOption('52');await page.locator('#remember_bssid').check();await page.locator('#sleep_mode').uncheck();
  const advanced=page.waitForResponse(r=>r.url().endsWith('/advanced/submit'));
  await page.locator('#advanced_button').click();assert.equal((await(await advanced).json()).success,true);
  assert.equal((await state()).tx_power,52);assert.equal((await state()).power_save,0);
  await page.locator('.tab').nth(0).click();await page.locator('#ap_list a').filter({hasText:'Test Wi-Fi'}).click();
  await expect(page.locator('#ssid')).toHaveValue('Test Wi-Fi');
  for(const selector of ['#password','#language']){
   const field=page.locator(selector);
   await page.evaluate(()=>document.activeElement?.blur());
   const border=await field.evaluate(el=>getComputedStyle(el).borderColor);
   await field.focus();await expect(field).toHaveCSS('border-color',border);
   await expect(field).toHaveCSS('outline-style','none');await expect(field).not.toHaveCSS('box-shadow','none');
  }
  await page.locator('#password').fill('wrong-password');
  const passwordToggle=page.locator('.password-toggle');
  await expect(passwordToggle).toHaveAttribute('aria-label',/\S+/);
  await expect(passwordToggle.locator('.password-icon-hide')).toBeVisible();
  await expect(passwordToggle.locator('.password-icon-show')).toBeHidden();
  await passwordToggle.press('Space');
  await expect(page.locator('#password')).toHaveAttribute('type','text');
  await expect(passwordToggle.locator('.password-icon-show')).toBeVisible();
  await expect(passwordToggle.locator('.password-icon-hide')).toBeHidden();
  await passwordToggle.press('Enter');
  await expect(page.locator('#password')).toHaveAttribute('type','password');
  await expect(passwordToggle.locator('.password-icon-hide')).toBeVisible();
  await expect(page.locator('#password')).toHaveValue('wrong-password');
  await page.locator('#button').click();
  await expect(page.locator('#error')).not.toBeEmpty();await expect(page.locator('#loadingOverlay')).not.toHaveClass(/show/);assert.equal((await state()).count,0);
  await page.locator('#password').fill('synthetic-correct');await page.locator('#button').click();
  await page.waitForURL('**/done.html?**');assert.equal(new URL(page.url()).searchParams.get('lang'),lang);
  const message=new URL(page.url()).searchParams.get('message');assert.ok(message);await expect(page.locator('#message')).toHaveText(message);
  if(lang==='zh-CN'){
   await expect(page.locator('.card')).toHaveCSS('padding-block-start','14px');
   assert.equal(await page.evaluate(()=>document.documentElement.scrollWidth),320);
   await recordDOM(page,'C06');
  }
  await expect.poll(async()=> (await state()).exited).toBe(true);
  assert.equal((await state()).handoff,true);assert.equal((await state()).count,1);
  await call('/__reload');assert.deepEqual(JSON.parse((await call('/saved/list')).body),['Test Wi-Fi']);assert.equal(JSON.parse((await call('/advanced/config')).body).max_tx_power,52);
  if(['en-US','zh-CN','ja-JP'].includes(lang)){await page.goto(base+'/?lang='+lang);await page.screenshot({path:path.join(out,'portal-'+lang+'.png'),fullPage:true});}
  assert.deepEqual(errors,[]);await c.close();
 });
 await scenario('SAVED-NETWORK ordering deletion escaping and reload',async()=>{
  await call('/__reset');
  for(const ssid of ['First','Second','<img src=x onerror=alert(1)>'])assert.equal(JSON.parse((await call('/submit',JSON.stringify({ssid,password:''}))).body).success,true);
  await call('/saved/set_default?index=2');assert.deepEqual(JSON.parse((await call('/saved/list')).body),['First','<img src=x onerror=alert(1)>','Second']);
  const c=await browser.newContext();const page=await c.newPage();await page.goto(base+'/?lang=en-US');await expect(page.locator('#saved_list li')).toHaveCount(3);assert.equal(await page.locator('#saved_list img').count(),0);
  await page.locator('#saved_list li').last().locator('button').first().click();await expect(page.locator('#saved_list li').first()).toContainText('Second');
  await page.locator('#saved_list li').first().locator('button').last().click();await expect(page.locator('#saved_list li')).toHaveCount(2);
  await call('/__reload');assert.equal(JSON.parse((await call('/saved/list')).body).length,2);await c.close();
 });
 await scenario('CURRENT-WIFI reload uses the current settings without an NVS write',async()=>{
  await call('/__reset');await call('/__seed_old_wifi');await call('/__fail_commit','true');
  assert.deepEqual(JSON.parse((await call('/__reload')).body),{});
  assert.deepEqual(JSON.parse((await call('/saved/list')).body),[]);
  await call('/__fail_commit','false');
  assert.equal(JSON.parse((await call('/submit',JSON.stringify({ssid:'Test Wi-Fi',password:'synthetic-correct'}))).body).success,true);
  await call('/__reload');assert.deepEqual(JSON.parse((await call('/saved/list')).body),['Test Wi-Fi']);
 });
 await scenario('WIFI-BYTE-LIMIT exact UTF-8 SSID and key length over browser HTTP',async()=>{
  await call('/__reset');
  const context=await browser.newContext();
  try {
   const page=await context.newPage();await page.goto(base+'/?lang=en-US');
   const ssid='中'.repeat(10)+'ab';
   const password='ab'.repeat(32);
   assert.equal(Buffer.byteLength(ssid,'utf8'),32);
   const submit=(ssid,password)=>page.evaluate(async payload=>{
    const response=await fetch('/submit',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify(payload)});
    return response.json();
   },{ssid,password});
   assert.equal((await submit(ssid+'c',password)).success,false);
   assert.equal((await submit(ssid,password+'c')).success,false);
   assert.equal((await state()).count,0);
   assert.equal((await submit(ssid,password)).success,true);
   assert.equal((await state()).handoff,true);
   await call('/__reload');
   assert.deepEqual(JSON.parse((await call('/saved/list')).body),[ssid]);
  }finally{await context.close();}
 });
 await scenario('SDK-STORAGE failure and invalid input do not report success',async()=>{
  await call('/__reset');await call('/__fail_commit','true');assert.equal(JSON.parse((await call('/submit',JSON.stringify({ssid:'unsaved',password:''}))).body).success,false);assert.equal((await state()).exited,false);assert.equal((await state()).count,0);
  await call('/__fail_commit','false');
  for(const body of [{ssid:'x'.repeat(33),password:''},{ssid:'x',password:'x'.repeat(65)},{ssid:'',password:''}])assert.equal(JSON.parse((await call('/submit',JSON.stringify(body))).body).success,false);
  for(const index of ['-1','99','0x0','abc'])assert.equal((await call('/saved/delete?index='+index)).status,400);
  assert.equal((await call('/advanced/submit',JSON.stringify({max_tx_power:999,remember_bssid:true,sleep_mode:true}))).status,400);
  assert.equal((await call('/advanced/submit','{}',{origin:'https://attacker.test'})).status,400);
  assert.equal((await call('/submit','{}',{origin:'https://attacker.test'})).status,403);
  assert.equal(JSON.parse((await call('/exit')).body).success,false);
 });
 await scenario('WIFI-SCAN empty result and HTTP failure recover without stale networks',async()=>{
  await call('/__reset');
  const context=await browser.newContext({viewport:{width:320,height:740}});
  try {
   const page=await context.newPage();
   const scan=response=>new URL(response.url()).pathname==='/scan';
   const first=page.waitForResponse(scan);
   await page.goto(base+'/?lang=en-US');
   const initial=await (await first).json();
   assert.equal(initial.aps.length,3);
   await expect(page.locator('#ap_list a')).toHaveCount(3);
   await expect(page.locator('#ap_list a').last()).toContainText('<img src=x onerror=alert(1)>');
   await expect(page.locator('#ap_list img')).toHaveCount(0);
   const meta=page.locator('#ap_list .ap-meta');
   await expect(meta).toHaveCount(3);
   const edges=await meta.evaluateAll(items=>items.map(item=>item.getBoundingClientRect().right));
   assert.equal(new Set(edges).size,1);
   assert.equal(await page.evaluate(()=>document.documentElement.scrollWidth),320);

   await call('/__clear_scan');
   const empty=await page.waitForResponse(scan);
   assert.equal(empty.status(),200);
   assert.deepEqual(await empty.json(),{support_5g:false,aps:[]});
   await expect(page.locator('#ap_list a')).toHaveCount(0);

   await page.route('**/scan',route=>route.fulfill({status:503,body:'scan temporarily unavailable'}),{times:1});
   const failure=await page.waitForResponse(scan);
   assert.equal(failure.status(),503);
   await expect(page.locator('#ap_list a')).toHaveCount(0);
   await expect(page.locator('#language')).toBeEnabled();

   await call('/__reset');
   const recovery=await page.waitForResponse(scan);
   assert.equal(recovery.status(),200);
   await expect(page.locator('#ap_list a').filter({hasText:'Test Wi-Fi'})).toBeVisible();
  }finally{await context.close();}
 });
 await scenario('SAVED-DEFAULT rejects invalid indexes and keeps ordering on save failure',async()=>{
  await call('/__reset');
  const context=await browser.newContext();
  try {
   const page=await context.newPage();await page.goto(base+'/?lang=en-US');
   const get=uri=>page.evaluate(async path=>{
    const response=await fetch(path);
    return {status:response.status,body:await response.text()};
   },uri);
   assert.equal((await get('/saved/set_default?index=0')).status,400);
   for(const ssid of ['First','Second']){
    const response=await call('/submit',JSON.stringify({ssid,password:''}));
    assert.equal(JSON.parse(response.body).success,true);
   }
   for(const query of ['', '?index=-1','?index=2','?index=abc','?index=0x0','?index=']){
    assert.deepEqual(await get('/saved/set_default'+query),{status:400,body:'Invalid network index'});
   }
   const original=await get('/saved/list');
   assert.deepEqual(JSON.parse(original.body),['Second','First']);
   assert.deepEqual(await get('/saved/set_default?index=0'),{status:200,body:'{}'});
   await call('/__fail_commit','true');
   assert.deepEqual(JSON.parse((await get('/saved/set_default?index=1')).body),{success:false,error:'Save failed'});
   assert.deepEqual(await get('/saved/list'),original);
   await call('/__reload');
   assert.deepEqual(await get('/saved/list'),original);
  }finally{await context.close();}
 });
 await scenario('WIFI-EXIT repeat is idempotent and foreign origin cannot complete provisioning',async()=>{
  await call('/__reset');
  const exit=()=>call('/exit');
  assert.deepEqual(JSON.parse((await exit()).body),{success:false,error:'Network not configured'});
  const saved=await call('/submit',JSON.stringify({ssid:'Test Wi-Fi',password:'synthetic-correct'}));
  assert.equal(JSON.parse(saved.body).success,true);
  assert.equal((await call('/exit','',{origin:'https://outside.invalid'})).status,403);
  assert.equal((await state()).exited,false);
  const success=await exit();
  assert.deepEqual(JSON.parse(success.body),{success:true});
  const exited=await state();
  assert.equal(exited.exited,true);
  assert.equal(exited.count,1);
  assert.equal(exited.handoff,true);
  const repeat=await exit();
  assert.equal(repeat.status,success.status);
  assert.equal(repeat.body,success.body);
  assert.deepEqual(await state(),exited);
 });
 await scenario('WIFI-CAPTIVE all probe aliases redirect with device language and reject unknown paths',async()=>{
  const context=await browser.newContext();
  try {
   const paths=['/hotspot-detect.html','/generate_204','/mobile/status.php','/check_network_status.txt',
    '/ncsi.txt','/connecttest.txt','/redirect','/canonical.html','/success.txt','/fwlink/',
    '/connectivity-check.html','/portal.html','/library/test/success.html'];
   const check=async (uri,lang)=>{
    const response=await context.request.get(base+uri,{maxRedirects:0});
    assert.equal(response.status(),302,uri);
    const target=new URL(response.headers().location);
    assert.equal(target.origin,'http://192.168.4.1');
    assert.equal(target.pathname,'/');
    assert.equal(target.searchParams.get('lang'),lang);
    assert.equal(target.searchParams.get('_'),'1000000');
    assert.equal(await response.text(),'');
   };
   await call('/__captive_language','en');
   for(const uri of paths)await check(uri,'en-US');
   for(const [lang,expected] of [['ja','ja-JP'],['zh-CN','zh-CN']]){
    await call('/__captive_language',lang);
    await check('/generate_204?source=probe',expected);
   }
   const missing=await context.request.get(base+'/missing-captive-probe.html',{maxRedirects:0});
   assert.equal(missing.status(),404);
   assert.equal(missing.headers().location,undefined);
  }finally{await context.close();}
 });
}finally{
 fs.writeFileSync(path.join(out,'results.json'),JSON.stringify({radio_and_nvs:'SDK substitutes; production handlers/settings executed',cases:results,passed:results.filter(r=>r.passed).length,failed:results.filter(r=>!r.passed).length},null,2)+'\n');
 fs.writeFileSync(path.join(out,'web-dom.json'),JSON.stringify(domStates));
 await browser.close();await new Promise(resolve=>server.close(resolve));backend.stdin.end();
}
