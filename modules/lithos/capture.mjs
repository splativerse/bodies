// Optional development tool. Only this command imports the external study.
import assert from 'node:assert/strict'
import { createHash } from 'node:crypto'
import { readFileSync, writeFileSync } from 'node:fs'
import { resolve } from 'node:path'
import { pathToFileURL } from 'node:url'

const [, , root, mode = '--check'] = process.argv
if (!root || !['--check', '--write'].includes(mode))
  throw Error('Usage: node capture.mjs LITHOS_ROOT [--check|--write]')
const source = name => resolve(root, 'src', name + '.js')
const load = name => import(pathToFileURL(source(name)))
const { defaults, studies, fields, worlds, rocks, derive, grade } = await load('model')
const { recipe, restore } = await load('atlas')
const { specimen, measure, deposit } = await load('rock')
const hash = x => createHash('sha256').update(x).digest('hex')
const entries = (obj, fn) => Object.fromEntries(Object.entries(obj).map(([k, v]) => [k, fn(v, k)]))
const seed = 1729
const catalog = {
  version: 1, seed,
  sources: Object.fromEntries(['model', 'atlas', 'rock', 'app'].map(k => [k, hash(readFileSync(source(k)))])),
  three: JSON.parse(readFileSync(resolve(root, 'node_modules/three/package.json'))).version,
  defaults,
  fields: entries(fields, ({ items, min, max, log }) => items ? { items } : { min, max, log }),
  studies: entries(studies, ([overrides, axes]) => ({ overrides, axes, survey: axes.length === 2 })),
  worlds: entries(worlds, ({ note, ...weights }, world) => ({
    ...weights, nativeOrigin: derive({ ...defaults, world }).origin,
  })),
  materials: entries(rocks, (properties, material) => ({
    ...properties, typical: derive({ ...defaults, material }).origin,
  })),
}
// Verify the compact origin lookup even for counterfactual material overrides.
for (const [world, site] of Object.entries(catalog.worlds))
  for (const [material, rock] of Object.entries(catalog.materials))
    assert.equal(derive({ ...defaults, world, material }).origin,
      material === site.native ? site.nativeOrigin : rock.typical)

function dimensions(g) {
  const { min, max } = g.boundingBox
  assert.equal(min.y, 0)
  return max.clone().sub(min).toArray()
}

function record(label, patch, s = seed, level = 3) {
  const params = { ...defaults, ...patch }
  const { w, r, ...resolved } = derive(params)
  const { geometry: g, material, userData } = specimen(s, params, level)
  assert.deepEqual(restore(userData).base, params)
  const stats = measure(g)
  const { position, normal, color } = g.attributes
  for (const attr of [position, normal, color]) assert(attr.array.every(Number.isFinite))
  const result = {
    label, seed: s, level, patch, resolved, grade: grade(params.size),
    sizeM: dimensions(g), vertices: position.count, ...stats, massKg: stats.volume * r.density,
    roughness: material.roughness, metalness: material.metalness,
    // A small sample of corresponding surface locations, normals and linear RGB.
    probes: [0, Math.floor(position.count / 2), position.count - 1].map(i =>
      [position, normal, color].map(a => Array.from(a.array.subarray(3 * i, 3 * i + 3)))),
  }
  g.dispose()
  material.dispose()
  return result
}

// Keep the original 96 coverage cases in order, then add controlled comparisons.
const specimens = [record('default', {})]
for (const [name, [patch]] of Object.entries(studies)) specimens.push(record(name, patch))
for (const [key, f] of Object.entries(fields))
  for (const value of f.items ?? [f.min, f.max])
    specimens.push(record(key + ' ' + value, { [key]: value }))
assert.equal(specimens.length, 96)
for (const size of [2, 4, 64, 256]) specimens.push(record('boundary', { size }))
for (const s of [0, 1, 4294967295]) specimens.push(record('seed', {}, s))
for (const origin of fields.origin.items.slice(1))
  specimens.push(record('fresh', { origin, exposure: 0 }))
for (const [world, site] of Object.entries(worlds))
  if (!site.wind) for (const wind of [0, 100]) specimens.push(record('still', { world, wind }))
for (let level = 1; level <= 6; level++)
  specimens.push(record('detail', { world: 'Comet', exposure: 100 }, 7, level))

// The study reports three-seed means. Keep unrounded individual observations.
const wear = []
for (const world of Object.keys(worlds)) {
  for (const exposure of [0, 33, 67, 100]) {
    const patch = { world, exposure, size: 450 }
    const seeds = [7, 199, seed]
    const sphericity = seeds.map(s => {
      const mesh = specimen(s, { ...defaults, ...patch }, 5)
      const value = measure(mesh.geometry).sphericity
      mesh.geometry.dispose()
      mesh.material.dispose()
      return value
    })
    wear.push({ patch, level: 5, seeds, sphericity })
  }
}

const deposits = []
for (const sorting of [0, 50, 100]) {
  const patch = { world: 'Titan', size: 450, exposure: 67 }
  const group = deposit(seed, { ...defaults, ...patch }, sorting)
  const members = group.children.map(mesh => {
    const { seed, level, params: { size, form } } = mesh.userData
    const { x, z } = mesh.position
    const sizeM = dimensions(mesh.geometry)
    mesh.geometry.dispose()
    mesh.material.dispose()
    return { seed, level, size, form, sizeM, x, z, yaw: mesh.rotation.y }
  })
  deposits.push({ patch, seed, sorting, members })
}

const arrays = []
function array(study, axes, n, survey = false) {
  const state = { seed, base: { ...defaults, ...studies[study][0] }, axes, n, survey }
  const data = recipe(state)
  assert.deepEqual(restore(data), state)
  const cells = []
  data.rows.forEach((line, i) => line.forEach((p, j) => {
    if (p) cells.push([i, j, ...axes.map(key => p[key])])
  }))
  arrays.push({ study, axes, n, survey, height: data.rows.length, width: data.rows[0].length,
    count: cells.length, sha256: hash(JSON.stringify(cells)) })
}
for (const [name, { axes, survey }] of Object.entries(catalog.studies)) array(name, axes, 4, survey)
array('Shape & wear', ['world', 'origin'], 8)
array('Shape & wear', ['size', 'form', 'material'], 5)
const axes = ['world', 'material', 'origin', 'fabric', 'form', 'size', 'pores', 'stress']
array('Shape & wear', axes.slice(0, 6), 3)
array('Shape & wear', axes, 2)

function save(name, text) {
  const path = new URL(name, import.meta.url)
  if (mode === '--write') writeFileSync(path, text)
  else if (readFileSync(path, 'utf8') !== text) throw Error('Reference mismatch in ' + name)
}
save('catalog.json', JSON.stringify(catalog, null, 2) + '\n')
for (const [name, rows] of Object.entries({ specimens, wear, deposits, arrays })) {
  save(name + '.jsonl', rows.map(row => JSON.stringify(row)).join('\n') + '\n')
  console.log(mode, rows.length, name)
}
