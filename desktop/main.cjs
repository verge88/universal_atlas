const {app,BrowserWindow,protocol,shell,session}=require('electron');
const path=require('node:path');
const fs=require('node:fs/promises');
protocol.registerSchemesAsPrivileged([{scheme:'atlas',privileges:{standard:true,secure:true,supportFetchAPI:true,corsEnabled:true}}]);
const root=path.join(__dirname,'site');
const types={'.html':'text/html; charset=utf-8','.js':'text/javascript; charset=utf-8','.mjs':'text/javascript; charset=utf-8','.json':'application/json; charset=utf-8','.css':'text/css; charset=utf-8','.png':'image/png','.svg':'image/svg+xml','.txt':'text/plain; charset=utf-8'};
const csp="default-src 'self'; script-src 'self' 'unsafe-inline'; style-src 'self' 'unsafe-inline'; img-src 'self' data: blob:; connect-src 'self'; object-src 'none'; base-uri 'none'; frame-src 'none'";
function allowed(url){try{const u=new URL(url);return u.protocol==='atlas:'&&u.hostname==='local'}catch{return false}}
function openExternal(url){try{if(new URL(url).protocol==='https:')shell.openExternal(url)}catch{}}
function createWindow(){
 const w=new BrowserWindow({width:1440,height:900,minWidth:640,minHeight:480,autoHideMenuBar:true,backgroundColor:'#02050e',webPreferences:{nodeIntegration:false,contextIsolation:true,sandbox:true,webSecurity:true}});
 w.webContents.setWindowOpenHandler(({url})=>{openExternal(url);return {action:'deny'}});
 w.webContents.on('will-navigate',(e,url)=>{if(!allowed(url)){e.preventDefault();openExternal(url)}});
 w.loadURL('atlas://local/index.html');
}
app.whenReady().then(()=>{
 protocol.handle('atlas',async req=>{
  try{
   if(!allowed(req.url)||req.method!=='GET')return new Response('Forbidden',{status:403});
   const u=new URL(req.url);const relative=decodeURIComponent(u.pathname).replace(/^\/+/, '')||'index.html';
   const file=path.resolve(root,relative);
   const safe=path.relative(root,file);
   if(safe.startsWith('..')||path.isAbsolute(safe))return new Response('Forbidden',{status:403});
   const data=await fs.readFile(file);return new Response(data,{headers:{'Content-Type':types[path.extname(file)]||'application/octet-stream','Content-Security-Policy':csp,'X-Content-Type-Options':'nosniff'}});
  }catch{return new Response('Not found',{status:404})}
 });
 session.defaultSession.setPermissionRequestHandler((_wc,_permission,callback)=>callback(false));
 createWindow();app.on('activate',()=>{if(BrowserWindow.getAllWindows().length===0)createWindow()});
});
app.on('window-all-closed',()=>{if(process.platform!=='darwin')app.quit()});
