<script lang="ts">
  import { Search, Check, ChevronLeft, ChevronRight, ChevronsUp } from '@lucide/svelte'
  import {action, trimLabel, groups, knobActions, type Motion} from './deck'
  import {motions,named,type Editor} from './state.svelte'
  let {editor:e,back}:{editor:Editor,back:()=>void}=$props()
  let results=$derived(e.catalog.filter(a=>(e.category==='All'||a.group===e.category)&&
    (a.name+' '+a.group+' '+a.code).toLowerCase().includes(e.query.trim().toLowerCase())))
  let list:HTMLElement
  function step(delta:number){
    if(e.selection.kind==='key')e.select({kind:'key',index:(e.selection.index+16+delta)%16})
  }
  function setMotion(m:Motion){if(e.selection.kind==='knob')e.selection.motion=m}
</script>
<div class="inspector">
  <button class="back small" onclick={back}><ChevronsUp size={16}/>Back to deck</button>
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
        {#if e.current.chord}<small>{e.current.chord.map(code=>action(code).name).join(' + ')}</small>
        {:else}<small>{e.current.group} · {e.current.code}</small>{/if}
      </div>
      {#if e.key}
        <label>Key label<input aria-label="Key label" maxlength="6" value={e.key.name} oninput={ev=>{if(e.key)e.key.name=ev.currentTarget.value=trimLabel(ev.currentTarget.value)}}/></label>
      {:else if e.selection.kind==='knob'}
        <select aria-label="Knob action" value={e.selection.motion} onchange={event=>setMotion(event.currentTarget.value as Motion)}>
          {#each motions as motion}<option value={motion}>{knobActions[motion]}</option>{/each}
        </select>
      {/if}
    </div>
  </div>
  <div class="paint">
    <label><input aria-label="Layer color" type="color" bind:value={e.layer.layer_color}/>Layer color</label>
    {#if e.key}
      <label><input aria-label="Key color" type="color" value={e.key.color} oninput={ev=>{if(e.key)e.key.color=ev.currentTarget.value}}/>Key color</label>
      <button class="small" disabled={e.key.color==='#000000'} onclick={()=>{if(e.key)e.key.color='#000000'}}>{e.key.color==='#000000'?'Inherited':'Use layer'}</button>
    {/if}
  </div>
  <label class="search"><Search size={17}/><input aria-label="Search actions" type="search" placeholder="Search actions or key codes" bind:value={e.query} oninput={()=>list.scrollTop=0}/></label>
  <div class="categories">
    {#each groups as group}<button aria-pressed={group===e.category} onclick={()=>{e.category=group;list.scrollTop=0}}>{group}</button>{/each}
  </div>
  <div class="actions" bind:this={list}>
    {#each results as a (a.code)}
      {@const Icon=a.icon}
      <button aria-pressed={e.code===a.code} onclick={()=>e.assign(a.code)}>
        {#if Icon}<Icon size={16}/>{/if}{a.name}{#if e.code===a.code}<Check size={14}/>{/if}
      </button>
    {:else}
      <div class="empty">No matching actions. <button class="small" onclick={()=>e.resetSearch()}>Clear filters</button></div>
    {/each}
  </div>
  <div class="save spread">
    <small aria-live="polite">{e.dirty?'Unsaved edits':'Up to date'}</small>
    <button class="neutral" disabled={!e.dirty||e.busy} onclick={()=>e.undo()}>Discard</button>
    <button class="cta" aria-label="Save edits" disabled={!e.dirty||e.busy||e.stale} onclick={()=>e.save()}>{e.busy?'Saving…':'Save edits'}</button>
  </div>
</div>
