<script lang="ts">
  import {onDestroy} from 'svelte'
  import {Activity} from '@lucide/svelte'
  import {health,request,type Health} from './api'
  import type {Editor} from './state.svelte'
  import {directions} from './deck'
  let {e}:{e:Editor}=$props()
  const labels=[
    ...Array.from({length:16},(_,i)=>'Key '+String(i+1).padStart(2,'0')),
    ...['Left','Right'].flatMap(side=>['turn right','turn left','press','hold','double press'].map(a=>side+' knob · '+a)),
    ...Object.values(directions).map(d=>'Wave '+d)
  ]
  let history=$state<number[]>([])
  function describe(code:number){
    const names=Object.values(directions), first=Math.floor(code/10)%10-1, last=names[code%10-1]
    const start=names[first]
    return ['',
      start+' · return '+names[first^1],start+' → '+last+' · matched',start+' → '+last+' · wrong return',
      start+' · timed out',start+' · cancelled',last+' · inactive',last+' · waiting for cooldown and hand clearance',
      last+' · Simple'][Math.floor(code/100)]
  }
  let modal:HTMLDialogElement
  let running=$state(false), pending=$state(false), latest=$state(0), mask=$state(0), seconds=$state(0)
  let count=$derived(labels.filter((_,i)=>mask&(1<<i)).length)
  let timer:ReturnType<typeof setTimeout>, session=0
  let warning=$state('')
  function record(h:Health){
    running=!!h.testing
    if(!running)return
    history=h.waves??[]
    latest=(h.event??0)&63
    mask=(h.seen??mask)|(latest?1<<(latest-1):0)
    seconds=h.testSeconds??60
  }
  async function poll(id:number){
    if(id!==session||!running)return
    try{
      const h=await health()
      if(id!==session)return
      warning=''
      record(h)
    }catch{
      if(id!==session)return
      warning='Connection lost. The deck resumes normal input after 60 seconds.'
    }
    if(id===session&&running)timer=setTimeout(()=>poll(id),warning?1250:300)
  }
  async function toggle(start:boolean){
    if(pending)return
    const id=++session
    clearTimeout(timer)
    pending=true
    warning=''
    if(start){history=[];mask=latest=0;modal.showModal()}
    try{
      const h=await request<Health>('test','POST',{start})
      if(id!==session)return
      record(h)
      if(start&&!running)warning='Control testing unavailable.'
      if(!start)modal.close()
    }catch{
      // A dropped response may have reached the hardware. Keep Stop available.
      running=true
      warning='No response. Retry Stop or wait 60 seconds for normal input.'
    }finally{
      pending=false
      if(running&&session===id)timer=setTimeout(()=>poll(id),300)
    }
  }
  function close(){if(!pending){if(running)void toggle(false);else modal.close()}}
  onDestroy(()=>{session++;clearTimeout(timer)})
</script>
<div class="tools">
  <h2><Activity size={21}/>Control test</h2>
  {#if e.health.oledOnline===false}<p role="alert">Display offline. Retrying automatically.</p>{/if}
  {#if e.health.gestureOnline===false}<p role="alert">Gesture sensor offline. Retrying automatically.</p>{/if}
  {#if e.health.gestureBlocked}<p role="status">Clear the space above the gesture sensor to resume swipes.</p>{/if}
  <p>Release all keys and knobs first. Testing pauses shortcuts for up to 60 seconds.</p>
  <button class="neutral" disabled={pending||e.dirty||e.stale} onclick={()=>toggle(true)}>Test controls</button>
</div>
<dialog bind:this={modal} aria-label="Control test" oncancel={ev=>{ev.preventDefault();close()}}>
  <div class="tools">
    <div class="spread"><h2>Control test</h2><strong>{count} / 32</strong></div>
    <p>{pending?'Contacting deck…':running?'Shortcuts paused · '+seconds+' s remaining':'Test ended · Shortcuts active'}</p>
    {#if warning}<p role="alert">{warning}</p>{/if}
    <strong aria-live="polite">{latest?labels[latest-1]:'Waiting for input'}</strong>
    {#if history.length}
      <div aria-live="polite">{#each history.slice(-4) as code}<p>{describe(code)}</p>{/each}</div>
    {/if}
    <div class="grid">
      {#each labels as name,i}
        <span class:seen={!!(mask&(1<<i))} class:last={i===latest-1} class:wide={i>=16} title={name}>
          {mask&(1<<i)?'✓ ':''}{i<16?i+1:name}
        </span>
      {/each}
    </div>
    <button class="cta" disabled={pending} onclick={close}>{running?'Stop test':'Close'}</button>
  </div>
</dialog>
<style>
  .tools{display:grid;gap:14px;min-width:0}
  h2{display:flex;align-items:center;gap:9px;font-size:20px}
  strong,h2 :global(svg){color:var(--accent)}
  p{color:var(--hint);line-height:1.5;font-size:14px}
  dialog{width:min(94vw,510px);border:1px solid var(--edge);border-radius:18px;background:var(--card);color:var(--ink);padding:20px}
  dialog::backdrop{background:#010817ba}
  .grid{display:grid;grid-template-columns:repeat(4,minmax(0,1fr));gap:5px;overflow:auto;max-height:52dvh}
  span{border:1px solid var(--edge);border-radius:7px;padding:6px;font-size:12px;text-align:center}
  .wide{grid-column:span 2}
  .seen{background:var(--selected);color:var(--accent)}
  .last{border-color:var(--accent)}
</style>
