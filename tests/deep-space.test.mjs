import test from 'node:test';import assert from 'node:assert/strict';import {rng,galaxyPoints,mapRecords} from '../site/deep-space.mjs';
test('determinism and finite points',()=>{for(const t of ['spiral','elliptical','irregular']){const a=galaxyPoints(42,100,t);assert.equal(a.length,100);assert.deepEqual(a,galaxyPoints(42,100,t));assert.notDeepEqual(a,galaxyPoints(43,100,t));assert.ok(a.flat().every(Number.isFinite))}});
test('invalid count',()=>assert.throws(()=>galaxyPoints(0,200001)));
test('redshift filter preserves nearby objects',()=>{const a={distance:5},b={distance:10,z:.2},c={distance:20,z:.5};assert.deepEqual(mapRecords([a,b,c],.3),[a,b])});
