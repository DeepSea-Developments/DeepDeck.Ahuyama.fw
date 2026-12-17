<script lang="ts">
  import { Search, Check, ChevronLeft, ChevronRight, ChevronsUp, CircleDot, RotateCw, RotateCcw, Timer, Copy, ArrowUp, ArrowDown, ArrowLeft, ArrowRight, Shrink, Expand } from '@lucide/svelte'
  import Advanced from './Advanced.svelte'
  import {modifierSearch,modifierAlias,action, trimLabel, groups, waves, directions, knobActions, type Motion} from './deck'
  import {keys,encoder} from './deck'
  import {chordName,macroName} from './macros'
  import {motions,named,type Editor} from './state.svelte'
  let {editor:e,back}:{editor:Editor,back:()=>void}=$props()
  let results=$derived(e.catalog.filter(a=>(e.category==='All'||a.group===e.category)&&
    (a.name+' '+a.group+' '+a.code+' '+modifierSearch(a.code)+(a.chord?' '+chordName(a.chord)+' '+a.chord.map(modifierSearch).join(' '):'')).toLowerCase().includes(e.query.trim().toLowerCase())))
  const review=$derived.by(()=>{
    const before=e.snapshot.layers[e.active],after=e.layer
    const changed:string[][]=[]
    const note=(title:string,a:string,b:string)=>{if(a!==b)changed.push([title,a||'Blank',b||'Blank'])}
    const label=(id:number)=>action(id,e.catalog).name+' ('+id+')'
    const prev=keys(before)
    keys(after).forEach((k,i)=>{
      const title='Key '+(i+1)
      note(title,label(prev[i].key_code),label(k.key_code))
      note(title+' label',prev[i].name,k.name)
      note(title+' color',prev[i].color,k.color)
    })
    note('Layer color',before.layer_color,after.layer_color)
    for(const side of ['left','right'] as const)for(const motion of motions){
      note(side+' knob · '+knobActions[motion],label(encoder(before,side)[motion]),label(encoder(after,side)[motion]))
    }
    for(const dir of waves)note('Wave '+directions[dir],label(before.gesture_map[dir]),label(after.gesture_map[dir]))
    return changed
  })
  const turnIcons={single_press:CircleDot,cw:RotateCw,ccw:RotateCcw,long_press:Timer,double_press:Copy}
  const waveIcons={up:ArrowUp,down:ArrowDown,left:ArrowLeft,right:ArrowRight,near:Shrink,far:Expand}
  let list:HTMLElement
  function step(delta:number){
    if(e.selection.kind==='key')e.select({kind:'key',index:(e.selection.index+16+delta)%16})
  }
  function setMotion(m:Motion){if(e.selection.kind==='knob')e.selection.motion=m}
</script>
<div class="inspector">
  <button class="back small" onclick={back}><ChevronsUp size={16}/>Back to deck</button>
  {#if e.selection.kind==='gesture'}
    <div class="waves" role="group" aria-label="Gestures">
    <div class="wave-grid">
      {#each waves as direction,i}
        {@const Icon=waveIcons[direction]}
        {@const inactive=e.health.gestures?.compound&&(direction==='near'||direction==='far')}
        <button disabled={inactive||e.health.gestureOnline===false} aria-label={'Wave '+directions[direction]} aria-pressed={e.selection.kind==='gesture'&&e.selection.direction===direction}
          onclick={()=>e.select({kind:'gesture',direction})}>
          <Icon size={18}/><strong>{directions[direction]}</strong>
          <small>{action(e.layer.gesture_map[direction],e.catalog).name}</small>
          {#if e.health.gestures?.compound}<small>{inactive?'Inactive':'Return '+directions[waves[i^1]]}</small>{/if}
        </button>
      {/each}
    </div>
    <p>{e.health.gestures?.compound?'Compound · Swipe in this direction and back. Near and Far are inactive.':'One gesture triggers one action.'} Choose Unassigned to disable it. Wake on approach is separate.</p>
    {#if e.health.gestureOnline===false}<p>Gesture sensor offline.</p>
    {:else if e.health.gestures}<p>Change mode and test gestures in Device.</p>{/if}
    </div>
  {:else if e.selection.kind==='knob'}
    {@const side=e.selection.side}
    <div class="motions" role="group" aria-label="Knob action">
      {#each motions as m}
        {@const Icon=turnIcons[m]}
        {@const name=action(encoder(e.layer,side)[m],e.catalog).name}
        <button data-motion={m} aria-label={knobActions[m]} aria-pressed={e.selection.kind==='knob'&&e.selection.motion===m}
          title={knobActions[m]+' · '+name} onclick={()=>setMotion(m)}>
          <Icon size={19}/><b>{knobActions[m]}</b><small>{name}</small>
        </button>
      {/each}
    </div>
  {/if}
  <div class="selection">
    <div class="spread">
      <span class="kicker">{named(e.selection)} · {e.layer.name}</span>
      {#if e.selection.kind==='key'}<div class="step">
        <button aria-label="Previous key" onclick={()=>step(-1)}><ChevronLeft size={17}/></button>
        <button aria-label="Next key" onclick={()=>step(1)}><ChevronRight size={17}/></button>
      </div>{/if}
    </div>
    <div class="spread current">
      <div><h2>{e.current.name}</h2>
        {#if e.current.chord || e.current.steps}<small>{macroName({key:e.current.chord??[],steps:e.current.steps})}</small>
        {:else}<small>{e.current.group} · {e.current.code}</small>{/if}
      </div>
      {#if e.key}
        <label>Key label<input aria-label="Key label" maxlength="6" value={e.key.name} oninput={ev=>{if(e.key)e.key.name=ev.currentTarget.value=trimLabel(ev.currentTarget.value)}}/></label>
      {/if}
    </div>
  </div>
  {#if e.key&&e.health.behaviors}<Advanced {e}/>{/if}
  <div class="paint">
    <label><input aria-label="Layer color" type="color" bind:value={e.layer.layer_color}/>Layer color</label>
    {#if e.key}
      <label><input aria-label="Key color" type="color" value={e.key.color} oninput={ev=>{if(e.key)e.key.color=ev.currentTarget.value}}/>Key color</label>
      <button class="small" disabled={e.key.color==='#000000'} onclick={()=>{if(e.key)e.key.color='#000000'}}>{e.key.color==='#000000'?'Inherited':'Use layer'}</button>
    {/if}
  </div>
  <label class="search"><Search size={17}/><input aria-label="Search actions" type="search" placeholder="Search actions or key codes" bind:value={e.query} oninput={()=>list.scrollTop=0}/></label>
  <div class="categories">
    {#each groups as group}<button aria-label={group==='Macros'?'Filter macros':undefined} aria-pressed={group===e.category} onclick={()=>{e.category=group;list.scrollTop=0}}>{group}</button>{/each}
  </div>
  {#if e.category==='Mouse'||e.current.group==='Mouse'}
    <small>{e.health.mouseV2
      ?'Speed sets the next pointer step to 4, 15 or 48 units. Reconnecting resets it to normal. Horizontal scrolling and buttons 4–5 depend on host support.'
      :'Update the deck firmware to assign mouse controls.'}</small>
  {/if}
  {#if e.category==='Lights'||e.current.group==='Lights'}
    <small>{e.health.lightingShortcuts
      ?'Toggle returns to the last effect. Brightness changes by 5%. Speed applies to animated effects only.'
      :'Update the deck firmware to assign lighting controls.'}</small>
  {/if}
  <div class="actions" bind:this={list}>
    {#each results as a (a.code)}
      {@const Icon=a.icon}
      <button aria-label={a.name} aria-pressed={e.code===a.code}
        disabled={a.group==='Mouse'&&!e.health.mouseV2||a.group==='Lights'&&!e.health.lightingShortcuts}
        onclick={()=>e.assign(a.code)}>
        {#if Icon}<Icon size={16}/>{/if}
        {#if a.chord || a.steps}
          <span class="shortcut">{a.name}<small>{macroName({key:a.chord??[],steps:a.steps})}</small></span>
        {:else if modifierAlias(a.code)}
          <span class="modifier">{a.name}<small>{modifierAlias(a.code)}</small></span>
        {:else}{a.name}{/if}
        {#if e.code===a.code}<Check size={14}/>{/if}
      </button>
    {:else}
      <div class="empty">No matching actions. <button class="small" onclick={()=>e.resetSearch()}>Clear filters</button></div>
    {/each}
  </div>
  {#if review.length}
    <details class="waves review">
      <summary>Review {review.length} {review.length===1?'change':'changes'} · {e.layer.name}</summary>
      {#each review as [field,prev,next]}
        <p><b>{field}</b> {prev} → {next}</p>
      {/each}
    </details>
  {/if}
  <div class="save spread">
    <small aria-live="polite">{e.dirty?'Unsaved edits':'Up to date'}</small>
    <button class="neutral" disabled={!e.dirty||e.busy} onclick={()=>e.undo()}>Discard</button>
    <button class="cta" aria-label="Save edits" disabled={!e.dirty||e.busy||e.stale} onclick={()=>e.save()}>{e.busy?'Saving…':'Save edits'}</button>
  </div>
</div>

<style>
  .waves {background:var(--card);border:1px solid var(--edge);border-radius:var(--r);padding:10px 15px}
  summary {cursor:pointer;color:var(--accent);font-size:14px}
  .wave-grid {display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:6px;margin:12px 0}
  .wave-grid button {flex-direction:column;align-items:start;gap:3px;min-width:0;padding:8px;border:1px solid var(--edge);border-radius:8px;font-size:13px}
  .wave-grid small {max-width:100%;white-space:nowrap;overflow:hidden;text-overflow:ellipsis}
  .wave-grid button:is(:hover,[aria-pressed=true]) {background:var(--selected);border-color:var(--accent);color:var(--accent)}
  .review p{margin-top:8px;overflow-wrap:anywhere}
  .review b{display:block;color:var(--accent)}
  p {font-size:13px;line-height:1.5}
  .motions{display:grid;grid-template-columns:repeat(5,minmax(0,1fr));gap:5px}
  .motions button{flex-direction:column;align-items:center;justify-content:flex-start;padding:10px 3px;gap:5px;border-radius:10px;border:1px solid var(--edge);background:var(--card);font-size:12px;overflow-wrap:anywhere}
  .motions button:is(:hover,[aria-pressed=true]){color:var(--accent);background:var(--selected);border-color:var(--accent)}
  .motions b,.motions small{max-width:100%}
  .motions small{font-size:11px}
  .current>div{min-width:0;overflow-wrap:anywhere}
  .actions button:has(.shortcut){grid-column:1/-1;padding:5px 10px;justify-content:space-between}
  @container design (max-width:430px){.motions{grid-template-columns:repeat(3,minmax(0,1fr))}}
  .modifier{display:grid;line-height:1.2;text-align:left;min-width:0}
  .modifier small{font-size:11px;color:var(--hint);overflow-wrap:anywhere}
  .shortcut{display:grid;text-align:left;min-width:0;padding-block:5px}
  .shortcut small{font-size:13px;line-height:1.5;overflow-wrap:anywhere;white-space:normal}
</style>
