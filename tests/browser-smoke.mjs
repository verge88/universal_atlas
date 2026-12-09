import {chromium} from 'playwright';
import {spawn} from 'node:child_process';
import assert from 'node:assert/strict';
import {mkdir} from 'node:fs/promises';
const port=18765,base='http://127.0.0.1:'+port+'/';
const server=spawn(process.env.PYTHON||'python',['-m','http.server',String(port),'--bind','127.0.0.1','--directory','site'],{stdio:'ignore'});
let browser;
try{
 for(let i=0;i<50;i++){try{if((await fetch(base+'build-info.json')).ok)break}catch{}if(i===49)throw Error('HTTP server not ready');await new Promise(r=>setTimeout(r,200))}
 browser=await chromium.launch({headless:true,args:['--use-gl=angle','--use-angle=swiftshader','--enable-unsafe-swiftshader']});
 await mkdir('build/browser-smoke',{recursive:true});
 const cases=[
 ['index.html','#status',/объектов/],
 ['solar.html','#clock',/UTC/],
 ['stream.html','#status',/блоков/],
 ['planet.html','#status',/Высота/],
 ['deep.html','#status',/объектов/],
 ['blackhole.html','#status',/Горизонт/]
 ];
 for(const [path,selector,ready] of cases){
  const page=await browser.newPage({viewport:{width:720,height:480},deviceScaleFactor:1});
  const errors=[];page.on('pageerror',e=>errors.push(e.message));page.on('console',m=>{if(m.type()==='error'&&/THREE|shader|GLSL|WebGL|Uncaught/i.test(m.text()))errors.push(m.text())});
  page.on('request',req=>{if(!req.url().startsWith(base)&&!req.url().startsWith('data:'))errors.push('Unexpected external request: '+req.url())});
  try{
   await page.goto(base+path,{waitUntil:'load',timeout:45000});
   await page.waitForFunction(([selector,regex])=>new RegExp(regex).test(document.querySelector(selector)?.textContent||''),[selector,ready.source],{timeout:45000});
   await page.locator('canvas').first().waitFor({state:'visible',timeout:30000});
   await page.locator('#atlas-navigation').waitFor();
   if(path==='index.html'){await page.locator('#search').fill('Sun');await page.locator('#results button').first().click();await page.waitForFunction(()=>document.querySelector('#detail').textContent.includes('Sun'));await page.locator('#home').click();await page.locator('#flight').check();await page.locator('canvas').click({position:{x:650,y:200}});await page.keyboard.down('w');await page.waitForTimeout(150);await page.keyboard.up('w');await page.locator('#flight').uncheck()}
   if(path==='solar.html'){await page.locator('#target').selectOption('Mars');await page.waitForFunction(()=>document.querySelector('#detail').textContent.includes('Марс'))}
   if(path==='planet.html'){await page.locator('#budget').selectOption('48');await page.locator('#rings').check();await page.locator('#near').click()}
   if(path==='deep.html'){await page.locator('#mode').selectOption('nebula');await page.waitForFunction(()=>document.querySelector('#status').textContent.includes('туманность'))}
   if(path==='blackhole.html'){await page.locator('#quality').selectOption('.4');await page.locator('#motion').uncheck()}
   await page.waitForTimeout(1200);
   const context=await page.locator('canvas').first().evaluate(c=>{const gl=c.getContext('webgl2');return !!gl&&!gl.isContextLost()});
   assert.ok(context,path+' WebGL2 context unavailable');
   const errorText=await page.locator('#error').count()?await page.locator('#error').textContent():'';
   assert.equal(errorText.trim(),'');
   assert.deepEqual(errors,[],path+' runtime errors');
   await page.screenshot({path:'build/browser-smoke/'+path+'.png',timeout:45000});
   console.log('PASS '+path);
  }catch(e){await page.screenshot({path:'build/browser-smoke/'+path+'.failed.png',timeout:10000}).catch(()=>{});throw e}
  finally{await page.close()}
 }
}finally{await browser?.close();server.kill()}
