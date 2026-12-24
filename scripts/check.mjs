import { readFileSync } from 'node:fs'
import { createHash } from 'node:crypto'
import { execFileSync } from 'node:child_process'
import { gzipSync } from 'node:zlib'
import assert from 'node:assert/strict'
const pkg = JSON.parse(readFileSync('package.json'))
const path = `${pkg.appid}.${pkg.version.replaceAll('.', '_')}.amr`
// Windows ships bsdtar (ZIP-capable); GNU tar on Linux cannot read AMR.
const archive = name => process.platform === 'win32'
  ? execFileSync('tar', name ? ['-xOf', path, name] : ['-tf', path])
  : execFileSync('unzip', name ? ['-p', path, name] : ['-Z1', path])
const extract = archive
assert.deepEqual(archive().toString().trim().split(/\r?\n/).sort(), ['app.js','icon.png','manifest.json'])
const manifest = JSON.parse(extract('manifest.json'))
for (const key of ['appid','version','appName','icon']) assert.equal(manifest[key], pkg[key])
assert.deepEqual(extract('icon.png'), readFileSync('icon.png'))
const app = extract('app.js')
assert.equal(manifest.cert['app.js'].size, app.length)
assert.equal(manifest.cert['app.js'].md5, createHash('md5').update(app).digest('hex'))
const native = readFileSync('build/pendial')
const hash = data => createHash('sha256').update(data).digest('hex')
assert.ok(app.includes(hash(native)))
for (const part of gzipSync(native).toString('base64').match(/.{1,1400}/g)) assert.ok(app.includes(part))
console.log(path, hash(readFileSync(path)), 'native:', hash(native))
