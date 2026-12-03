// Screenshots and console errors from the installed Chrome, no extra dependency.
// Usage: node tools/shot/shoot.mjs <baseUrl> <outDir> [route ...]
//   env CHROME=<path to chrome.exe>   env WIDTHS=360,768,1280   env THEMES=light,night
import { spawn } from 'node:child_process'
import { existsSync, mkdirSync, mkdtempSync, writeFileSync } from 'node:fs'
import { tmpdir } from 'node:os'
import { join } from 'node:path'

const [baseUrl, outDir, ...routes] = process.argv.slice(2)
if (!baseUrl || !outDir) {
  console.error('Usage: node tools/shot/shoot.mjs <baseUrl> <outDir> [route ...]')
  process.exit(2)
}
const CANDIDATES = [
  process.env.CHROME,
  'C:/Program Files/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Google/Chrome/Application/chrome.exe',
  'C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe',
].filter(Boolean)
const chrome = CANDIDATES.find((p) => existsSync(p))
if (!chrome) {
  console.error('No Chrome or Edge found. Set CHROME to its path.')
  process.exit(2)
}
const widths = (process.env.WIDTHS ?? '360,768,1280').split(',').map(Number)
const themes = (process.env.THEMES ?? 'light,night').split(',')
const port = 9300 + Math.floor(Math.random() * 500)
mkdirSync(outDir, { recursive: true })

const proc = spawn(
  chrome,
  [`--remote-debugging-port=${port}`, '--headless=new', '--no-first-run', '--disable-gpu', '--hide-scrollbars',
    `--user-data-dir=${mkdtempSync(join(tmpdir(), 'vf-shot-'))}`, 'about:blank'],
  { stdio: 'ignore' },
)
const sleep = (ms) => new Promise((r) => setTimeout(r, ms))

async function connect() {
  for (let i = 0; i < 50; i++) {
    try {
      const res = await fetch(`http://127.0.0.1:${port}/json/version`)
      return (await res.json()).webSocketDebuggerUrl
    } catch {
      await sleep(200)
    }
  }
  throw new Error('Chrome did not start')
}

const ws = new WebSocket(await connect())
await new Promise((r) => (ws.onopen = r))
let nextId = 1
const pending = new Map()
const listeners = []
ws.onmessage = (event) => {
  const msg = JSON.parse(event.data)
  if (msg.id && pending.has(msg.id)) {
    const { resolve, reject } = pending.get(msg.id)
    pending.delete(msg.id)
    msg.error ? reject(new Error(msg.error.message)) : resolve(msg.result)
  } else if (msg.method) {
    for (const l of listeners) l(msg)
  }
}
const send = (method, params = {}, sessionId) =>
  new Promise((resolve, reject) => {
    const id = nextId++
    pending.set(id, { resolve, reject })
    ws.send(JSON.stringify({ id, method, params, sessionId }))
  })

const { targetId } = await send('Target.createTarget', { url: 'about:blank' })
const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true })
const cmd = (m, p) => send(m, p, sessionId)
await cmd('Page.enable')
await cmd('Runtime.enable')
await cmd('Log.enable')

let problems = []
listeners.push((msg) => {
  if (msg.sessionId !== sessionId) return
  if (msg.method === 'Runtime.exceptionThrown') problems.push(`exception: ${msg.params.exceptionDetails.text} ${msg.params.exceptionDetails.exception?.description ?? ''}`)
  if (msg.method === 'Runtime.consoleAPICalled' && ['error', 'assert'].includes(msg.params.type))
    problems.push(`console.${msg.params.type}: ${msg.params.args.map((a) => a.value ?? a.description).join(' ')}`)
  if (msg.method === 'Log.entryAdded' && msg.params.entry.level === 'error')
    problems.push(`log: ${msg.params.entry.text} ${msg.params.entry.url ?? ''}`)
})

const list = routes.length ? routes : ['/']
let scriptId
let total = 0
for (const theme of themes) {
  if (scriptId) await cmd('Page.removeScriptToEvaluateOnNewDocument', { identifier: scriptId })
  ;({ identifier: scriptId } = await cmd('Page.addScriptToEvaluateOnNewDocument', {
    source: `try{localStorage.setItem('vf-theme','${theme}')}catch(e){}`,
  }))
  for (const width of widths) {
    await cmd('Emulation.setDeviceMetricsOverride', { width, height: 800, deviceScaleFactor: 1, mobile: width < 600 })
    for (const route of list) {
      problems = []
      await cmd('Page.navigate', { url: new URL(route, baseUrl).href })
      await sleep(Number(process.env.WAIT_MS ?? 1500))
      const metrics = await cmd('Runtime.evaluate', {
        expression: 'JSON.stringify({sw:document.documentElement.scrollWidth,iw:innerWidth,h:document.documentElement.scrollHeight})',
        returnByValue: true,
      })
      const m = JSON.parse(metrics.result.value)
      const shot = await cmd('Page.captureScreenshot', {
        format: 'png', captureBeyondViewport: true,
        clip: { x: 0, y: 0, width, height: Math.min(m.h, 3000), scale: 1 },
      })
      const name = `${(route === '/' ? 'ward' : route.replace(/[^a-z0-9]+/gi, '-').replace(/^-|-$/g, ''))}-${width}-${theme}.png`
      writeFileSync(join(outDir, name), Buffer.from(shot.data, 'base64'))
      const hscroll = m.sw > m.iw ? '  HORIZONTAL SCROLL' : ''
      console.log(`${name}  height ${m.h}${hscroll}${problems.length ? '  ERRORS: ' + problems.join(' | ') : ''}`)
      total += problems.length + (m.sw > m.iw ? 1 : 0)
    }
  }
}
ws.close()
proc.kill()
console.log(total ? `\n${total} problem(s).` : '\nNo console errors, no horizontal scroll.')
process.exit(total ? 1 : 0)
