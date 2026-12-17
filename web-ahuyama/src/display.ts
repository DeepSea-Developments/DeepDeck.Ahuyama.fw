import {keys,type Layer} from './deck'

// Seven scanlines per symbol, matching display_glyphs.h on the OLED.
export const icons=['None','Command','Shift','Option','Control','Music','Play','Star','Pencil','Settings','Home']
export const symbols=['','⌘','⇧','⌥','⌃','♪','▶','★','✎','⚙','⌂','←','→','↑','↓','↵','⌫','⎋']
const bytes=['','6caa7c287caa6c','10385492282838','00c63824120e00','00102844820000','0e0a0e0868e060','80e0f8fef8e080','1010fe7c386c44','060a14284ca0e0','105438ee385410','1038549244547c','001020fe201000','000804fe040800','10385492101010','10101092543810','00022242fe4020','3e426a926a423e','70880acf888870']
export const paths=bytes.map(hex=>{
  let d=''
  for(let y=0;y<7;y++){
    const row=parseInt(hex.slice(2*y,2*y+2),16)
    for(let x=0;x<8;x++)if(row&(128>>x))d+='M'+x+' '+y+'h1v1h-1z'
  }
  return d
})
export function oledCharacter(c:string){
  return symbols.includes(c)||/^[ -~\u00a0-\u00ff]$/.test(c)?c:'?'
}
export function unsupported(layer:Layer){
  const text=layer.name+keys(layer).map(k=>k.name).join('')
  return [...new Set([...text].filter(c=>oledCharacter(c)!==c))].join(' ')
}
export function parts(text:string,width:number){
  const runs:{left:number,text:string,id:number}[]=[]
  let left=0
  for(const c of text){
    const id=symbols.indexOf(c)
    const last=runs[runs.length-1]
    if(id>0)runs.push({left,text:'',id})
    else if(last&&last.id===0)last.text+=oledCharacter(c)
    else runs.push({left,text:oledCharacter(c),id:0})
    left+=id>0?8:width
  }
  return runs
}

function canvas(){
  const node=document.createElement('canvas')
  node.width=128
  node.height=64
  return node.getContext('2d')!
}
export function imageData(hex:string){
  if(!/^[a-f0-9]{2048}$/.test(hex))throw Error('Invalid startup artwork.')
  const ctx=canvas()
  ctx.fillStyle='black'
  ctx.fillRect(0,0,128,64)
  for(let i=0;i<1024;i++){
    const value=parseInt(hex.slice(i*2,i*2+2),16)
    ctx.fillStyle='white'
    for(let x=0;x<8;x++)if(value&(128>>x))ctx.fillRect(i%16*8+x,i>>4,1,1)
  }
  return ctx.canvas.toDataURL('image/png')
}
export async function readArt(file:File){
  const error=Error('Choose a 128 × 64 PNG up to 64 KiB.')
  if(file.size<33||file.size>65536)throw error
  const view=new DataView(await file.slice(0,24).arrayBuffer())
  if(view.getUint32(0)!==0x89504e47||view.getUint32(4)!==0x0d0a1a0a||
    view.getUint32(8)!==13||view.getUint32(12)!==0x49484452||
    view.getUint32(16)!==128||view.getUint32(20)!==64)throw error
  const img=new Image()
  img.src=URL.createObjectURL(file)
  const ctx=canvas()
  try{
    await img.decode()
    if(img.naturalWidth!==128||img.naturalHeight!==64)throw error
    ctx.drawImage(img,0,0)
  }catch{throw error}finally{URL.revokeObjectURL(img.src)}
  const pixels=ctx.getImageData(0,0,128,64).data
  const packed=new Uint8Array(1024)
  for(let i=0;i<8192;i++){
    const p=i*4
    if((pixels[p]*299+pixels[p+1]*587+pixels[p+2]*114)*pixels[p+3]>=128000*255)
      packed[i>>3]|=128>>(i%8)
  }
  if(packed.every(x=>x===0)||packed.every(x=>x===255))throw Error('Include light and dark pixels in the logo.')
  return Array.from(packed,b=>b.toString(16).padStart(2,'0')).join('')
}
