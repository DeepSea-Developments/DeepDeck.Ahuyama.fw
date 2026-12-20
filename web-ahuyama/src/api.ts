import versionText from '../../version.txt?raw'
import {currentEffect,payload,type Effect,type Bank,type Wake} from './lighting'
import type {ResolvedLayer} from './share'
import {waves, rows, knobActions, type Layer} from './deck'
import {macroData, macroPayload, sameMacro, type MacroList, type Macro} from './macros'

export type GestureOptions = {compound:boolean, feedback:boolean, sensitivity:number, window:number, cooldown:number}
export type Energy={highlight:boolean,color:string,fadeMs:number,dimSeconds:number,offSeconds:number,dimPercent:number}
export type DisplaySettings={contrast:number,compact:boolean,icons:number[]}
export type Health = {
  displaySettings?:boolean,display?:DisplaySettings
  gestures?:GestureOptions, waves?:number[]
  version:string, unlocked:boolean, loginRequired:boolean, bluetooth:boolean, hotspot:boolean,
  layer:number, layers:number, macros:number, revision:number, errors:number, profileBytes:number, trusted:boolean,
  uptime?:number,reset?:number,freeHeap?:number,lowHeap?:number,largest?:number,recovery?:boolean,
  testing?:boolean, event?:number, seen?:number, testSeconds?:number, oledOnline?:boolean, gestureOnline?:boolean, gestureBlocked?:boolean,
  wifiSetupMenu?:boolean, wifiNetworks?:boolean, network?:string, ip?:string, rssi?:number, channel?:number
  behaviors?:boolean, bondCount?:number
  mouseV2?:boolean
  lightingShortcuts?:boolean
  energySettings?:boolean
  programEvent?:number
}
export type Snapshot = {management?:Management,health:Health, layers:Layer[], led:Bank, wake:Wake, energy?:Energy} & ReturnType<typeof macroData>
export class Locked extends Error {}
export const stale = 'Settings changed on the deck. Reload before editing further.'

export async function request<T>(path:string, method='GET', body?:unknown, revision?:number):Promise<T>{
  const controller=new AbortController()
  const timeout=setTimeout(()=>controller.abort(),9000)
  try{
    const headers:Record<string,string>={}
    if(revision!=null)headers['If-Match']='"'+revision+'"'
    const binary=body instanceof Blob
    if(body!==undefined)headers['Content-Type']=binary?'application/octet-stream':'application/json'
    const response=await fetch('/api/'+path,{
      method,credentials:'same-origin',cache:'no-store',mode:'same-origin',redirect:'error',
      signal:controller.signal,headers,body:binary?body:JSON.stringify(body)
    })
    if(response.status===412||response.status===409)throw Error(stale)
    if(response.status===403)throw new Locked(path==='pair'?'Check the six digits or request a new code.':'Approval expired. Sign in again.')
    if(!response.ok)throw Error('DeepDeck returned '+response.status+'. Check the connection and settings.')
    return await response.json()
  }catch(error){
    if(error instanceof TypeError || controller.signal.aborted)
      throw Error('DeepDeck did not respond. Check Wi-Fi and retry.')
    throw error
  }finally{clearTimeout(timeout)}
}

export const pair=(code:string,remember:boolean)=>request('pair','POST',{code:Number(code),remember})
export const signOut=()=>request('lock','POST',{})
const firmwareVersion=versionText.trim()
export async function health(){
  const h=await request<Health>('health')
  if(!h.loginRequired || (h.version!==firmwareVersion && h.version!==firmwareVersion+'T'))throw Error('This editor requires Phoenix '+firmwareVersion+' firmware.')
  if(!h.unlocked)throw new Locked('Enter the Edit code shown on your DeepDeck.')
  if(!Number.isInteger(h.revision)||!Number.isInteger(h.layers)||h.layers<1||h.layers>10||
     !Number.isInteger(h.layer)||h.layer<0||h.layer>=h.layers)throw Error('Invalid deck status.')
  return h
}

const validCode=(value:number)=>Number.isInteger(value)&&value>=0&&value<=65535
const color=(value:string)=>/^#[0-9a-f]{6}$/i.test(value)
async function readLayer(uuid:string){
  if(!/^[a-zA-Z0-9_-]{1,36}$/.test(uuid))throw Error('Invalid layer identifier.')
  // GET omits the UUID. PUT needs the UUID and all maps, including gestures.
  const data=await request<Layer>('layers?uuid='+uuid)
  if(!data.name||typeof data.active!=='boolean'||!color(data.layer_color)||
    !rows.every(r=>data[r]?.length===4&&data[r].every(k=>validCode(k.key_code)&&typeof k.name==='string'&&color(k.color)))||
    ![data.left_encoder_map,data.right_encoder_map].every(map=>map&&Object.keys(map).length===5&&
       Object.keys(knobActions).every(k=>validCode(map[k as keyof typeof map])))||
    !data.gesture_map||Object.keys(data.gesture_map).length!==6||!waves.every(id=>validCode(data.gesture_map[id])))
    throw Error('Incomplete layer data. Reload before editing.')
  return {...data,uuid}
}
export async function load():Promise<Snapshot>{
  const first=await health()
  const names=await request<LayerIndex>('layers/layer_names')
  const management=names.limit&&names.nameBytes?{limit:names.limit,nameBytes:names.nameBytes,share:names.share}:undefined
  if(names.data.length!==first.layers||new Set(names.data.map(l=>l.uuid)).size!==first.layers)throw Error(stale)
  const layers:Layer[]=[]
  for(const {uuid} of names.data)layers.push(await readLayer(uuid))
  const data=macroData(await request<MacroList>('macros'))
  if(data.macros.length!==first.macros)throw Error(stale)
  const led=await readLights()
  const energy=first.energySettings?await request<Energy>('energy'):undefined
  const wake=await request<Wake>('proximity')
  const {brightness}=led
  if(!Number.isInteger(brightness)||brightness<0||brightness>100)throw Error('Invalid brightness.')
  const last=await health()
  if(last.revision!==first.revision)throw Error(stale)
  return {health:last,layers,...data,led,wake,management,energy}
}

export async function saveMacro(draft:Macro,create:boolean,revision:number,remove=false){
  await checkRevision(revision)
  // An interrupted response may follow a successful commit. Verify before offering a retry.
  let failure:unknown
  try{
    await request('macros',create?'POST':'PUT',remove?{keycode:draft.keycode,remove:true}:macroPayload(draft),revision)
  }catch(err){
    if(err instanceof Locked||(err instanceof Error&&err.message===stale))throw err
    failure=err
  }
  const data=macroData(await request<MacroList>('macros'))
  const h=await health()
  if(h.revision===revision)throw failure||Error('Macro was not saved. Try again.')
  if(h.revision!==revision+1||h.macros!==data.macros.length||
     (remove?data.macros.some(m=>m.keycode===draft.keycode):!data.macros.some(m=>sameMacro(m,draft))))throw Error(stale)
  return {...data,health:h}
}

export async function saveLayer(next:Layer, previous:Layer, revision:number){
  const current=await readLayer(next.uuid)
  const h=await health()
  if(h.revision!==revision||JSON.stringify(current)!==JSON.stringify(previous))throw Error(stale)
  const result=await request<{saved:boolean,uuid:string}>('layers','PUT',next,revision)
  if(!result.saved||result.uuid!==next.uuid||JSON.stringify(await readLayer(next.uuid))!==JSON.stringify(next))
    throw Error('Save could not be verified. Reload to check the deck.')
  return confirmedRevision(revision)
}

// A newer generation after our readback may include somebody else's edits.
// Do not adopt that revision while keeping an older copy of the other settings.
async function confirmedRevision(revision:number,allowSame=false){
  const h=await health()
  if(h.revision!==revision+1&&!(allowSame&&h.revision===revision))throw Error(stale)
  return h
}

type Management = {limit:number,nameBytes:number,share?:number}
type LayerIndex = Partial<Management>&{data:{uuid:string}[]}
export type LayerOp = 'switch'|'move'|'delete'|'rename'|'enable'|'disable'|'duplicate'|'new'|'import'

function makeLayer(source:Layer, name:string, blank:boolean){
  const layer=structuredClone(source)
  layer.uuid=''
  layer.name=name
  layer.active=true
  if(blank){
    layer.layer_color='#71dbfa'
    for(const row of rows)layer[row]=layer[row].map(()=>({name:'',key_code:0,color:'#000000'}))
    for(const map of [layer.left_encoder_map,layer.right_encoder_map,layer.gesture_map]){
      for(const k of Object.keys(map))Object.assign(map,{[k]:0})
    }
  }
  return layer
}

// Reads use the saved IDs even when a physical control changed the active index.
export async function manageLayer(snapshot:Snapshot, selected:number, op:LayerOp, name='', to?:number, shared?:ResolvedLayer){
  const {management,health:{revision}}=snapshot
  const layers=snapshot.layers.slice()
  const source=layers[selected]
  const uuid=source.uuid
  const enabled=layers.filter(l=>l.active).length
  if(!management||((op==='new'||op==='duplicate'||op==='import')&&layers.length>=management.limit)||
    (op==='switch'&&!source.active)||((op==='delete'||op==='disable')&&source.active&&enabled===1))
    throw Error('Check the available and enabled layers.')
  await checkRevision(revision)
  let active=selected
  if(op==='new'||op==='duplicate'||op==='import'){
    if(op==='import'&&(!shared||management.share!==1))throw Error('Layer sharing is unavailable.')
    const layer=shared?{...shared.layer,name}:makeLayer(source,name,op==='new')
    const body=shared?{...layer,share:1,dependencies:shared.dependencies}
      :op==='duplicate'&&snapshot.health.displaySettings?{...layer,duplicate:source.uuid}:layer
    const result=await request<{saved:boolean,uuid:string}>('layers','POST',body,revision)
    if(!result.saved||!result.uuid||layers.some(l=>l.uuid===result.uuid))throw Error(stale)
    const saved=await readLayer(result.uuid)
    if(!sameLayer({...layer,uuid:result.uuid},saved))throw Error(stale)
    active=layers.push(saved)-1
  }else if(op==='enable'||op==='disable'||op==='rename'){
    const next=op==='rename'?{...source,name}:{...source,active:op==='enable'}
    await saveLayer(next,source,revision)
    layers[selected]=next
  }else{
    const result=await request<{saved?:boolean,layer?:number}>('layers/manage','POST',{op,uuid,to},revision)
    if(op==='switch'){
      if(result.layer!==selected)throw Error('Layer changed on the deck. Check the current layer.')
    }else{
      if(!result.saved)throw Error(stale)
      layers.splice(selected,1)
      if(op==='move'){
        layers.splice(to!,0,source)
        active=to!
      }
    }
  }
  const index=await request<LayerIndex>('layers/layer_names')
  const h=await health()
  if(h.revision!==revision+(op==='switch'?0:1)||h.layers!==layers.length||
    index.data.length!==layers.length||layers.some((l,i)=>l.uuid!==index.data[i].uuid))throw Error(stale)
  if(op==='delete')active=h.layer
  return {active,snapshot:{...snapshot,layers,health:h}}
}

// Firmware emits key fields in a fixed order. Create payloads may use another order.
function sameLayer(a:Layer,b:Layer){
  const sorted=(layer:Layer)=>JSON.stringify(layer,(_k,v)=>v&&typeof v==='object'&&!Array.isArray(v)
    ?Object.fromEntries(Object.keys(v).sort().map(k=>[k,v[k]])):v)
  return sorted(a)===sorted(b)
}

async function readLights(){
  const bank=await request<Bank>('led')
  if(!Array.isArray(bank.effects)||!bank.effects.some(effect=>effect.mode===bank.mode))
    throw Error('Lighting settings are unavailable. Update the deck firmware.')
  return bank
}

async function checkRevision(revision:number){
  if((await health()).revision!==revision)throw Error(stale)
}

// Volatile, expiring updates never write flash. Check the revision on commit.
export async function previewLights(effect:Effect,home:boolean){
  const result=await request<{lightingQueued:boolean}>('led/preview','POST',home?{brightness:effect.brightness}:payload(effect))
  if(!result.lightingQueued)throw Error('Lighting is busy. Try again.')
}

export async function saveLights(effect:Effect,revision:number,home:boolean,isCurrent:()=>boolean){
  await checkRevision(revision)
  if(!isCurrent())return
  const patch=home?{brightness:effect.brightness}:payload(effect)
  const result=await request<{lightingQueued:boolean}>('led','POST',patch,revision)
  const led=await readLights()
  const actual=currentEffect(led)
  for(const [key,value] of Object.entries(patch)){
    if(actual[key as keyof Effect]!==value)throw Error('Lighting was not confirmed. Reload to check the deck.')
  }
  return {led,queued:result.lightingQueued,health:await confirmedRevision(revision,true)}
}

export async function saveEnergy(prefs:Energy,revision:number){
  await request('energy','POST',prefs,revision)
  const energy=await request<Energy>('energy')
  if(Object.keys(prefs).some(k=>prefs[k as keyof Energy]!==energy[k as keyof Energy]))
    throw Error('Highlight and idle settings were not confirmed. Reload to check the deck.')
  return {energy,health:await confirmedRevision(revision,true)}
}

export async function saveWake(next:Wake,previous:Wake,revision:number){
  await checkRevision(revision)
  const patch={enabled:next.enabled,threshold:next.threshold,
    ...(previous.timeoutEditable&&previous.timeout!==next.timeout?{timeout:next.timeout}:{})}
  const wake=await request<Wake>('proximity','POST',patch,revision)
  if(wake.enabled!==next.enabled||wake.threshold!==next.threshold||wake.timeout!==next.timeout)
    throw Error('Wake settings were not confirmed. Reload to check the deck.')
  return {wake,health:await confirmedRevision(revision)}
}

export function wifiValid(ssid:string,pass:string){
  const bytes=(s:string)=>new TextEncoder().encode(s).length
  return !ssid.includes('\0')&&!pass.includes('\0')&&bytes(ssid)>=1&&bytes(ssid)<=31&&
    bytes(pass)>=8&&bytes(pass)<=63&&bytes(JSON.stringify({ssid,pass}))<384
}
export async function downloadBackup(size:number){
  const res=await fetch('/api/profile',{cache:'no-store',mode:'same-origin',redirect:'error'})
  if(res.status===403)throw new Locked('Approval expired. Sign in again.')
  if(!res.ok)throw Error('Backup download failed.')
  const file=await res.blob()
  if(!size||file.size!==size)throw Error('Incomplete backup. Try again.')
  const link=document.createElement('a')
  link.href=URL.createObjectURL(file)
  link.download='DeepDeck-'+new Date().toISOString().slice(0,10)+'.ddp'
  link.click()
  setTimeout(()=>URL.revokeObjectURL(link.href),10000)
}
