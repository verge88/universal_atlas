import test from 'node:test';import assert from 'node:assert/strict';import {flightDelta} from '../site/flight.mjs';
const f=[0,0,-1],r=[1,0,0],u=[0,1,0];
test('relative motion and normalized diagonals',()=>{assert.deepEqual(flightDelta(new Set(['KeyW']),f,r,u,10,.1),[0,0,-1]);assert.ok(Math.abs(Math.hypot(...flightDelta(new Set(['KeyW','KeyD']),f,r,u,10,.1))-1)<1e-12)});
test('boost, cancellation and time clamp',()=>{assert.equal(flightDelta(new Set(['KeyE','ShiftLeft']),f,r,u,10,1)[1],5);assert.deepEqual(flightDelta(new Set(['KeyA','KeyD']),f,r,u,10,.1),[0,0,0])});
