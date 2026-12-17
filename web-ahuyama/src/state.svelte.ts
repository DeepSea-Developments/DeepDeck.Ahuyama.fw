import {action, directions, encoder, keys, label, type Slot, type Motion, knobActions} from './deck'
import {currentEffect,type Effect,type Wake} from './lighting'
import {macroProblem,sameMacro,type Macro} from './macros'
export type Page='Home'|'Keymap'|'Lighting'|'Device'|'Macros'
import * as api from './api'

function sameGestures(a:api.GestureOptions,b?:api.GestureOptions){
  return !!b&&a.compound===b.compound&&a.feedback===b.feedback&&a.sensitivity===b.sensitivity&&a.window===b.window&&a.cooldown===b.cooldown
}
const PREVIEW_MS=85
const SAVE_MS=450
type Change = {effect:Effect,home:boolean,due:number,led:boolean,energy?:api.Energy}

export const motions=Object.keys(knobActions) as Motion[]
export const num=(n:number)=>String(n+1).padStart(2,'0')
export const named=(id:Slot)=>id.kind==='gesture'?'Wave '+directions[id.direction]:id.kind==='key'?'Key '+num(id.index):(id.side==='left'?'Left':'Right')+' knob'

export class Editor {
  snapshot=$state.raw<api.Snapshot>(undefined!)
  active=$state(0)
  layer=$state<api.Snapshot['layers'][number]>(undefined!)
  health=$derived(this.snapshot?.health)
  catalog=$derived(this.snapshot?.catalog)
  macro=$state<Macro>()
  savedMacro=$derived(this.snapshot?.macros.find(m=>m.keycode===this.macro?.keycode))
  macroError=$derived(this.macro&&this.snapshot?macroProblem(this.macro,this.snapshot.limits,this.snapshot.macros):'')
  private get nextId(){
    const {limits,macros}=this.snapshot
    if(macros.length<limits.slots){
      for(let id=limits.minId;id<=limits.maxId;id++)if(!macros.some(m=>m.keycode===id))return id
    }
    return undefined
  }
  get canCreate(){return this.nextId!==undefined}
  removeMacro(){
    if(this.dirty||this.stale||!this.savedMacro)return
    const old=this.snapshot, saved=this.savedMacro
    return this.run(async()=>{
      const result=await api.saveMacro(saved,false,old.health.revision,true)
      this.snapshot={...old,...result}
      this.undo()
      this.message('Macro deleted')
    })
  }
  chooseMacro(id?:number){
    this.guard(()=>{
      if(id===undefined){
        const keycode=this.nextId
        if(keycode===undefined)return
        this.macro={keycode,name:'',key:[]}
      }else this.macro=structuredClone(this.snapshot.macros.find(m=>m.keycode===id))
    })
  }
  page=$state<Page>('Home')
  edit=$derived(this.page==='Keymap')
  light=$state<Effect>(undefined!)
  energy=$state<api.Energy>()
  wake=$state<Wake>(undefined!)
  gestures=$state<api.GestureOptions>()
  gestureDirty=$derived(!!this.gestures&&!sameGestures(this.gestures,this.health?.gestures))
  restarting=$state<''|'testing'|'forgot'>('')
  get brightness(){return this.light.brightness}
  lightState=$state<'idle'|'syncing'|'saved'|'failed'>('idle')
  private change?:Change
  private previewed?:Change
  private nextPreview=0
  private lightTimer?:ReturnType<typeof setTimeout>
  private sending=false
  private afterSave?:()=>void

  // A single writer owns preview and persistence. Inputs stay live during I/O.
  changeLight(values:Partial<Effect>){
    if(this.stale||this.locked||this.busy)return
    Object.assign(this.light,values)
    this.scheduleLight(true,this.change?.energy)
  }
  changeEnergy(values:Partial<api.Energy>){
    if(!this.energy||this.stale||this.locked||this.busy)return
    Object.assign(this.energy,values)
    this.scheduleLight(!!this.change?.led,{...this.energy})
  }
  private scheduleLight(led:boolean,energy?:api.Energy){
    this.change={effect:currentEffect(this.light),home:this.page==='Home',due:performance.now()+SAVE_MS,led,energy}
    this.lightState='syncing'
    this.error=''
    void this.syncLights()
  }
  private async syncLights(){
    if(this.sending||!this.change||this.lightState!=='syncing')return
    clearTimeout(this.lightTimer)
    const job=this.change
    const now=performance.now()
    const commit=!!this.afterSave||now>=job.due
    const next=job===this.previewed?job.due:Math.min(this.nextPreview,job.due)
    if(!commit&&now<next){
      this.lightTimer=setTimeout(()=>this.syncLights(),Math.ceil(next-now))
      return
    }
    this.sending=true
    try{
      if(!commit){
        this.nextPreview=now+PREVIEW_MS
        if(job.led)await api.previewLights(job.effect,job.home)
        if(job.energy&&job===this.change)
          await api.request('energy','POST',{...job.energy,preview:true},this.health.revision)
        this.previewed=job
      }else{
        if(job.led){
          const result=await api.saveLights(job.effect,this.health.revision,job.home,()=>job===this.change)
          if(!result)return
          this.snapshot={...this.snapshot,health:result.health,led:result.led}
          if(job!==this.change)return
          this.light=currentEffect(result.led)
          if(result.queued===false)this.message('Saved. The lighting controller is busy.')
        }
        if(job.energy){
          const result=await api.saveEnergy(job.energy,this.health.revision)
          this.snapshot={...this.snapshot,...result}
          if(job!==this.change)return
          this.energy={...result.energy}
        }
        this.change=this.previewed=undefined
        this.lightState='saved'
        const resume=this.afterSave
        this.afterSave=undefined
        resume?.()
      }
    }catch(err){
      this.afterSave=undefined
      this.lightState='failed'
      this.fail(err)
    }finally{
      this.sending=false
      if(this.lightState==='syncing')void this.syncLights()
    }
  }
  retryLights(){
    if(!this.change||this.stale||this.locked)return
    this.error=''
    this.lightState='syncing'
    this.change.due=0
    void this.syncLights()
  }
  flushLights(){
    if(this.change&&this.lightState==='syncing'){
      this.change.due=0
      void this.syncLights()
    }
  }
  selection=$state<Slot>({kind:'key',index:0})
  key=$derived(this.selection.kind==='key'?keys(this.layer)[this.selection.index]:null)
  code=$derived(this.selection.kind==='gesture'?this.layer.gesture_map[this.selection.direction]:this.selection.kind==='knob'?encoder(this.layer,this.selection.side)[this.selection.motion]:this.key!.key_code)
  current=$derived(action(this.code,this.catalog))
  dirty=$derived(!!this.snapshot&&(
    (this.page==='Macros'&&this.macro&&(this.savedMacro?!sameMacro(this.macro,this.savedMacro):!!(this.macro.name||this.macro.key.length||this.macro.steps?.length)))||
    JSON.stringify(this.layer)!==JSON.stringify(this.snapshot.layers[this.active])||
    this.lightState==='syncing'||this.lightState==='failed'||
    this.gestureDirty||JSON.stringify(this.wake)!==JSON.stringify(this.snapshot.wake)))
  query=$state('')
  category=$state('All')
  legends=$state(true)
  notice=$state('')
  error=$state('')
  locked=$state(false)
  busy=$state(false)
  stale=$state(false)
  pending=$state<null|(()=>void)>(null)
  timer:ReturnType<typeof setTimeout>|undefined
  polling=false
  message(text:string){
    this.notice=text
    clearTimeout(this.timer)
    this.timer=setTimeout(()=>this.notice='',2300)
  }
  fail(err:unknown){
    this.error=err instanceof Error?err.message:'Connection failed.'
    if(err instanceof api.Locked)this.locked=true
    if(this.error===api.stale)this.stale=true
  }
  async run(fn:()=>Promise<void>){
    if(this.busy)return
    this.busy=true
    this.error=''
    try{await fn()}catch(err){this.fail(err)}
    finally{this.busy=false}
  }
  connect(code='', remember=false){
    return this.run(async()=>{
      if(code)await api.pair(code,remember)
      if(this.dirty){
        const h=await api.health()
        this.locked=false
        if(h.revision!==this.health.revision)throw Error(api.stale)
        this.snapshot={...this.snapshot,health:h}
        if(this.change)this.retryLights()
        return
      }
      const fresh=await api.load()
      this.snapshot=fresh
      this.active=fresh.health.layer
      this.locked=this.stale=false
      this.undo()
    })
  }
  async poll(){
    if(this.restarting||this.busy||this.lightState==='syncing'||this.polling||this.locked||!this.snapshot||this.stale||document.hidden)return
    const old=this.snapshot
    this.polling=true
    try{
      const h=await api.health()
      if(this.busy||this.change||this.snapshot!==old)return
      if(h.revision===old.health.revision){
        this.snapshot={...old,health:h}
        return
      }
      if(this.dirty||this.pending)throw Error(api.stale)
      const fresh=await api.load()
      // The owner could have begun editing or saved during the network round trip.
      if(this.busy||this.change||this.snapshot!==old||this.locked)return
      if(this.dirty||this.pending)throw Error(api.stale)
      const selected=fresh.layers.findIndex(l=>l.uuid===old.layers[this.active].uuid)
      this.active=selected<0?fresh.health.layer:selected
      this.snapshot=fresh
      this.undo()
      this.message('Updated from the deck')
    }catch(err){if(!this.busy&&!this.change&&this.snapshot===old)this.fail(err)}
    finally{this.polling=false}
  }
  logout(){
    this.guard(()=>this.run(async()=>{
      await api.signOut()
      this.locked=true
      this.snapshot=undefined!
      this.page='Home'
      this.resetSearch()
    }))
  }
  save(){
    if(!this.dirty||this.stale||this.page==='Macros'&&this.macroError)return
    if(this.change){this.afterSave=()=>this.finish();this.retryLights();return}
    return this.run(async()=>{
      const old=this.snapshot
      if(this.page==='Macros'){
        const result=await api.saveMacro($state.snapshot(this.macro!),!this.savedMacro,old.health.revision)
        this.snapshot={...old,...result}
        this.macro!.program=this.savedMacro?.program
      }else if(this.gestureDirty){
        const health=await api.request<api.Health>('gestures','POST',this.gestures,old.health.revision)
        if(health.revision!==old.health.revision+1||!sameGestures(this.gestures!,health.gestures))
          throw Error(api.stale)
        this.snapshot={...old,health}
      }else if(this.page==='Device'){
        const result=await api.saveWake(this.wake,old.wake,old.health.revision)
        this.snapshot={...old,...result}
        this.wake=structuredClone(result.wake)
      }else{
        const layer=$state.snapshot(this.layer)
        const health=await api.saveLayer(layer,old.layers[this.active],old.health.revision)
        const layers=old.layers.slice()
        layers[this.active]=layer
        this.snapshot={...old,health,layers}
      }
      this.busy=false
      this.message('Saved to DeepDeck')
      this.finish()
    })
  }
  undo(){
    clearTimeout(this.lightTimer)
    this.change=this.previewed=this.afterSave=undefined
    this.lightState='idle'
    this.macro=structuredClone(this.savedMacro??this.snapshot.macros[0])
    if(this.page==='Macros'&&!this.stale)this.error=''
    this.layer=structuredClone(this.snapshot.layers[this.active])
    this.light=currentEffect(this.snapshot.led)
    this.energy=structuredClone(this.snapshot.energy)
    this.wake=structuredClone(this.snapshot.wake)
    this.gestures=structuredClone(this.health.gestures)
  }
  guard(fn:()=>void){
    if(this.lightState==='syncing'){
      this.afterSave=fn
      this.flushLights()
    }else if(this.dirty)this.pending=fn
    else fn()
  }
  finish(){const fn=this.pending;this.pending=null;fn?.()}
  discard(){this.undo();this.finish()}
  resetSearch(){this.query='';this.category='All'}
  go(page:Page){
    if(page!==this.page)this.guard(()=>{this.page=page;this.notice='';this.resetSearch();window.scrollTo(0,0)})
  }
  select(s:Slot){this.page='Keymap';this.notice='';this.selection=s;this.resetSearch()}
  switchLayer(i:number){
    if(i!==this.active)this.guard(()=>{this.active=i;this.undo();this.resetSearch()})
  }
  assign(code:number){
    if(this.selection.kind==='knob')encoder(this.layer,this.selection.side)[this.selection.motion]=code
    else if(this.selection.kind==='gesture')this.layer.gesture_map[this.selection.direction]=code
    else if(this.key){this.key.key_code=code;this.key.name=label(code,this.catalog)}
  }
}
