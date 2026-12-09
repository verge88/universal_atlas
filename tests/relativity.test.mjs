import test from 'node:test';import assert from 'node:assert/strict';import {scales,shadowAngle,impactParameter,trace,step,CRITICAL_B} from '../site/relativity.mjs';
test('Schwarzschild radii and mass scaling',()=>{const a=scales(1),b=scales(10);assert.ok(Math.abs(a.horizonKm-2.95325)<1e-8);assert.ok(Math.abs(b.iscoKm-10*a.iscoKm)<1e-10);assert.ok(Math.abs(a.photonKm/a.horizonKm-1.5)<1e-12);assert.throws(()=>scales(0))});
test('critical impact parameter and angle',()=>{assert.ok(Math.abs(impactParameter(30,shadowAngle(30))-CRITICAL_B)<1e-12);assert.ok(shadowAngle(60)<shadowAngle(30))});
test('capture and escape around critical impact',()=>{for(const r of [14,28,60]){const a=shadowAngle(r);assert.equal(trace(r,a*.8).state,'captured');assert.equal(trace(r,a*1.2).state,'escaped')}});
test('photon circular orbit is stationary',()=>{const [u,v]=step(1/3,0,.1);assert.ok(Math.abs(u-1/3)<1e-14);assert.ok(Math.abs(v)<1e-14)});
