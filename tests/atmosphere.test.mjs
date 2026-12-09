import test from 'node:test';import assert from 'node:assert/strict';
import {raySphere,rayleighPhase,miePhase,sunVector,opticalDensity,ATMOSPHERES} from '../site/atmosphere.mjs';
test('ray intersection outside, inside and miss',()=>{assert.deepEqual(raySphere([0,0,3],[0,0,-1],1),[2,4]);assert.deepEqual(raySphere([0,0,0],[1,0,0],1),[-1,1]);assert.equal(raySphere([0,0,3],[1,0,0],1),null)});
test('phase symmetry and forward Mie scattering',()=>{assert.equal(rayleighPhase(-1),rayleighPhase(1));assert.ok(rayleighPhase(1)>rayleighPhase(0));assert.ok(miePhase(1)>miePhase(-1)*100)});
test('unit sun and declining density',()=>{for(const a of [0,90,180,360])assert.ok(Math.abs(Math.hypot(...sunVector(a))-1)<1e-12);assert.equal(opticalDensity(0,.01),1);assert.ok(opticalDensity(.02,.01)<opticalDensity(.01,.01));assert.equal(ATMOSPHERES.rock.mie,0)});
