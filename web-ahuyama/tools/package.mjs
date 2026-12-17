import { readFileSync, writeFileSync, readdirSync } from 'node:fs'
import { gzipSync } from 'node:zlib'
import { createHash } from 'node:crypto'
import assert from 'node:assert/strict'

const read = name => readFileSync('dist/' + name, 'utf8')
const files = readdirSync('dist/assets')
assert.equal(files.length, 2, 'Check additional Vite output before embedding')
const js = read('assets/' + files.find(name => name.endsWith('.js')))
const css = read('assets/' + files.find(name => name.endsWith('.css')))
assert(!/<\/script/i.test(js) && !/<\/style/i.test(css))
const notices = ['svelte/LICENSE.md','@lucide/svelte/LICENSE','esm-env/LICENSE','clsx/license','devalue/LICENSE']
  .map(path => path+'\n'+readFileSync('node_modules/'+path,'utf8')).join('\n')
assert(!/<\/script/i.test(notices))
const html = read('index.html')
  .replace('</head>', () => '<script type="text/plain" id="notices">'+notices+'</script></head>')
  .replace(/<script [^>]*src="[^"]+\.js"[^>]*><\/script>/, () => '<script type="module">'+js+'</script>')
  .replace(/<link [^>]*href="[^"]+\.css"[^>]*>/, () => '<style>'+css+'</style>')
assert(html.includes(js) && html.includes(css))
const packed = gzipSync(html, {level:9})
writeFileSync('dist/deepdeck.html', html)
writeFileSync('dist/deepdeck.html.gz', packed)
const stats = {
  htmlBytes: Buffer.byteLength(html), gzipBytes: packed.length,
  jsBytes: Buffer.byteLength(js), cssBytes: Buffer.byteLength(css),
  sha256: createHash('sha256').update(packed).digest('hex')
}
writeFileSync('dist/size.json', JSON.stringify(stats,null,2)+'\n')
console.log(stats)
assert(packed.length <= 96*1024, 'Editor exceeds the compressed first-load target')
