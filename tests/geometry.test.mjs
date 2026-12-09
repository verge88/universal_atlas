import test from 'node:test';import assert from 'node:assert/strict';import {cartesian,displayPosition,visible} from '../site/geometry.mjs';
test('distance preserved',()=>{for(const a of [0,90,180,359])assert.ok(Math.abs(Math.hypot(...cartesian(a,40,123))-123)<1e-8)});
test('origin and compression',()=>{assert.deepEqual(displayPosition({ra:0,dec:0,distance:0},'cosmic').map(Math.abs),[0,0,0]);assert.ok(Math.abs(Math.hypot(...displayPosition({ra:30,dec:20,distance:999},'cosmic'))-60)<1e-8)});
test('visibility filters',()=>{assert.equal(visible({distance:31,kind:'star'},'local','all'),false);assert.equal(visible({distance:1,kind:'star'},'cosmic','planet'),false)});
