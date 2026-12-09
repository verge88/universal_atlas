const el=document.getElementById('build-info');
if(el){fetch('./build-info.json',{cache:'no-store'}).then(r=>{if(!r.ok)throw Error('not built');return r.json()}).then(b=>{el.textContent='Universal Atlas '+b.version+' · '+b.commit.slice(0,7)+(b.gaia?' · Gaia DR3':'');el.title='Сборка '+b.run+' · '+b.built_utc}).catch(()=>{el.textContent='Universal Atlas 0.6.0 · исходная версия (без отметки CI)'})}
