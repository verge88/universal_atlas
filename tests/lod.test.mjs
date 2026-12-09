import test from 'node:test';import assert from 'node:assert/strict';import {frontier,TileCache} from '../site/lod.mjs';
const leaf=(id,x)=>({id,center:[x,0,0],half:5,count:4,children:[]});
const root={id:'r',center:[0,0,0],half:10,count:4,children:[leaf('r0',-5),leaf('r1',5)]};
test('near refines, far keeps parent',()=>{assert.deepEqual(frontier(root,[0,0,0]).map(n=>n.id),['r0','r1']);assert.deepEqual(frontier(root,[1000,0,0]).map(n=>n.id),['r'])});
test('budgets prevent refinement',()=>{assert.deepEqual(frontier(root,[0,0,0],{maxPoints:7}).map(n=>n.id),['r']);assert.deepEqual(frontier(root,[0,0,0],{maxTiles:1}).map(n=>n.id),['r']);assert.equal(frontier(root,[0,0,0],{maxPoints:3}).length,0)});
test('cache coalesces, evicts, retries',async()=>{let calls=0;const c=new TileCache(async k=>{calls++;if(k==='bad')throw Error('bad');return k},1);await Promise.all([c.get('a'),c.get('a')]);assert.equal(calls,1);await c.get('b');await c.get('a');assert.equal(calls,3);await assert.rejects(c.get('bad'));await assert.rejects(c.get('bad'));assert.equal(calls,5)});
