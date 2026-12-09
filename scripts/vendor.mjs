// Copy pinned Three.js modules and their license into the distributable site.
import {cp,mkdir,readFile,writeFile,readdir,rm} from 'node:fs/promises';
const root=new URL('../',import.meta.url),site=new URL('site/',root),src=new URL('node_modules/three/',root),dst=new URL('vendor/three/',site);
await rm(dst,{recursive:true,force:true});await mkdir(dst,{recursive:true});
await cp(new URL('build/',src),new URL('build/',dst),{recursive:true});
await cp(new URL('examples/jsm/controls/',src),new URL('examples/jsm/controls/',dst),{recursive:true});
await cp(new URL('LICENSE',src),new URL('LICENSE',dst));
for(const file of await readdir(site)){
 if(!file.endsWith('.html'))continue;
 const url=new URL(file,site);let html=await readFile(url,'utf8');
 html=html.replaceAll('https://cdn.jsdelivr.net/npm/three@0.170.0/','./vendor/three/');
 await writeFile(url,html);
}
console.log('Pinned Three.js vendored into site; no CDN required.');
