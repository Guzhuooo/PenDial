import { readFileSync, writeFileSync } from 'node:fs'
import { createHash } from 'node:crypto'
import { gzipSync } from 'node:zlib'
const bin = readFileSync('build/pendial')
if (!bin.subarray(0, 6).equals(Buffer.from([127,69,76,70,2,1])) || bin.readUInt16LE(18) !== 183) throw Error('Expected ELF64 LE AArch64')
const sha = createHash('sha256').update(bin).digest('hex')
const chunks = gzipSync(bin).toString('base64').match(/.{1,1400}/g)
writeFileSync('src/binary.js', `export const sha = '${sha}'\nexport const chunks = ${JSON.stringify(chunks)}\n`)
