import test from 'node:test'
import assert from 'node:assert/strict'
import { readFileSync } from 'node:fs'
const source = p => 'data:text/javascript;base64,' + Buffer.from(p).toString('base64')
const js = name => readFileSync(`src/${name}.js`, 'utf8')
const { device } = await import(source(js('device').replace('./profile.js', source(js('profile')))))
const make = exec => device(exec, 'a'.repeat(64), ['YWJj'])
test('reject unknown keys and out of range settings before shell', () => {
  let calls = 0
  const api = make(() => { calls++; return true })
  for (const [key, value] of [['cpu', 1500], ['fps', 61], ['tip', '1'], ['__proto__', 0], ['shot;', 1]]) assert.equal(api.write(key, value), false)
  assert.equal(calls, 0)
})
test('shell failure never becomes success', () => {
  const api = make(() => { throw Error() })
  assert.equal(api.prepare(), false)
  assert.equal(api.write('cpu', 408), false)
  assert.equal(api.read('radio'), -1)
  assert.equal(api.read('tip'), -1)
})
test('supported controls route to the expected adapters', () => {
  let cmd
  const api = make(c => { cmd = c; return true })
  assert.ok(api.write('fps', 60)); assert.match(cmd, /max_fps 60/)
  assert.ok(api.write('shot', 1)); assert.match(cmd, /setsid .* watch/)
  assert.ok(api.write('tip', 0)); assert.match(cmd, /rm -f tip/)
  assert.ok(api.write('cpu', 0)); assert.match(cmd, /cpu 0/)
})
