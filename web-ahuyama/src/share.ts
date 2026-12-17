import {action,keys,knobActions,rows,type Layer,type Action} from './deck'

type Dependency={id:number,name:string,key:number[]}
type Share={format:string,version:number,layer:Omit<Layer,'uuid'>,macros:Dependency[]}
export type ResolvedLayer={layer:Layer,dependencies:{id:number,key:number[]}[]}

function check(ok:unknown){
  if(!ok)throw Error('Invalid layer file. Check the controls, names, colors and macros.')
}
function fields(obj:object,names:string[]){
  check(obj&&typeof obj==='object'&&!Array.isArray(obj)&&Object.keys(obj).length===names.length&&names.every(n=>Object.hasOwn(obj,n)))
}
function label(s:string,limit:number){
  check(typeof s==='string'&&!/[\x00-\x1f\x7f\ud800-\udfff]/u.test(s)&&new TextEncoder().encode(s).length<=limit)
}
function paint(s:string){check(typeof s==='string'&&/^#[0-9a-f]{6}$/.test(s))}
function usage(id:number){return (id>=4&&id<=164)||(id>=224&&id<=231)}
function macro(id:number){return id>=500&&id<=600}
function portable(id:number){
  return !id||usage(id)||(id>=168&&id<=174)||(id>=240&&id<=255)||(id>=400&&id<=402)||(id>=420&&id<=426)
}
const vectors=['left_encoder_map','right_encoder_map','gesture_map'] as const

export function exportLayer(source:Layer,catalog:Action[]):Share{
  const {uuid,...layer}=source
  const actions=new Set([...keys(source).map(k=>k.key_code),...vectors.flatMap(v=>Object.values(source[v]))])
  if(catalog.some(a=>a.program && actions.has(a.code)))throw Error('Use a full backup for layers with text or sequence macros.')
  const macros=catalog.filter(a=>macro(a.code)&&actions.has(a.code)).map(a=>({id:a.code,name:a.name,key:a.chord??[]}))
  return {format:'deepdeck-layer',version:1,layer,macros}
}

// Validate all file fields before generating an import. The preview stays local.
export function inspectLayer(file:Share,catalog:Action[]){
  if(file?.format!=='deepdeck-layer'||file.version!==1)throw Error('Expected a DeepDeck layer file, version 1.')
  fields(file,['format','version','layer','macros'])
  const l=file.layer
  fields(l,['name','active','layer_color',...rows,...vectors])
  label(l.name,14)
  check(l.name.trim()&&typeof l.active==='boolean')
  paint(l.layer_color)
  check(Array.isArray(file.macros)&&file.macros.length<=32)
  const required=new Map<number,Dependency>()
  for(const dep of file.macros){
    fields(dep,['id','name','key'])
    label(dep.name,9)
    check(dep.name&&Number.isInteger(dep.id)&&macro(dep.id)&&!required.has(dep.id)&&
      Array.isArray(dep.key)&&dep.key.length<=12&&dep.key.every(k=>Number.isInteger(k)&&usage(k)))
    required.set(dep.id,dep)
  }
  const resolved=new Map<number,number>()
  const notes:string[]=[]
  const blocked=new Set<string>()
  const deps=new Map<number,number[]>()
  const controls:string[]=[]
  function map(code:number,control:string){
    check(Number.isInteger(code)&&code>=0&&code<=65535)
    const dep=required.get(code)
    controls.push(control+' · '+(dep?.name??action(code,catalog).name))
    if(portable(code))return code
    if(!macro(code)){blocked.add('Unsupported action '+code+' on '+control+'.');return code}
    if(!dep)throw Error('Missing macro definition for code '+code+'.')
    if(resolved.has(code))return resolved.get(code)!
    const match=catalog.filter(a=>macro(a.code)&&a.chord&&a.chord.join()===dep.key.join())
    const named=match.filter(a=>a.name===dep.name)
    const target=named.length===1?named[0]:match.length===1?match[0]:undefined
    const chord=dep.key.map(k=>action(k).name).join(' + ')||'Empty'
    const description=dep.name+' ('+dep.id+') · '+chord
    if(target){
      notes.push(description+' → '+target.name+' ('+target.code+')')
      deps.set(target.code,dep.key)
    }else blocked.add(description+(match.length?' · Multiple matches. Rename a matching macro.':' · Create this macro first.'))
    resolved.set(code,target?.code??code)
    return target?.code??code
  }
  const layer:Layer=structuredClone({...l,uuid:''})
  let n=0
  for(const r of rows){
    check(Array.isArray(layer[r])&&layer[r].length===4)
    for(const key of layer[r]){
      fields(key,['name','key_code','color'])
      label(key.name,6)
      paint(key.color)
      key.key_code=map(key.key_code,'Key '+(++n)+' · '+key.name)
    }
  }
  for(const v of vectors){
    const obj:Record<string,number>=layer[v]
    const gestures=v==='gesture_map'
    fields(obj,gestures?['up','down','left','right','near','far']:Object.keys(knobActions))
    for(const k of Object.keys(obj)){
      const title=gestures?'Gesture '+k:(v==='left_encoder_map'?'Left':'Right')+' knob '+knobActions[k as keyof typeof knobActions]
      obj[k]=map(obj[k],title)
    }
  }
  check(resolved.size===required.size)
  const dependencies=Array.from(deps,([id,key])=>({id,key}))
  return {layer,dependencies,notes,blocked:[...blocked],controls}
}
