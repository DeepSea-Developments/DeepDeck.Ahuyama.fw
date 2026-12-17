<script lang="ts">
  import {modifierAlias,modifierSearch} from './deck'
  import {ArrowUp,ArrowDown,X,Plus,Search,Copy} from '@lucide/svelte'
  import {tick} from 'svelte'
  import {keys} from './deck'
  import {bytes,macroName,stepName,keyChoices,keyName,programSize,totalPause,otherBytes,type Step} from './macros'
  import {num,type Editor} from './state.svelte'

  let {e}:{e:Editor}=$props()
  const limits=$derived(e.snapshot.limits)
  const draft=$derived(e.macro)
  const uses=$derived(e.snapshot.layers.reduce((count,l)=>count+
    [...keys(l).map(k=>k.key_code),...Object.values(l.left_encoder_map),
      ...Object.values(l.right_encoder_map),...Object.values(l.gesture_map)].filter(id=>id===draft?.keycode).length,0))
  let search=$state('')
  let query=$state('')
  let choices=$state<HTMLElement>()
  let nameInput=$state<HTMLInputElement>()
  $effect(()=>{
    if(draft&&!e.savedMacro)nameInput?.focus()
  })
  const matches=(name:string,q:string)=>name.toLowerCase().includes(q.trim().toLowerCase())
  const slots=$derived(e.snapshot.macros.filter(m=>matches(m.name+' '+macroName(m)+' '+m.keycode,search)))
  const available=$derived(keyChoices.filter(code=>matches(keyName(code)+' '+code+' '+modifierSearch(code),query)))
  let selected=$state(0)
  let confirming=$state(false)
  const steps=$derived(draft?.steps)
  const step=$derived(steps?.[selected])
  const chord=$derived(step?'key' in step?step.key:undefined:draft?.key)
  const used=$derived(draft?otherBytes(draft,e.snapshot.macros)+programSize(draft):0)
  let timeline=$state<HTMLElement>()
  let text=$state<HTMLTextAreaElement>()
  let preview=$state(-1)
  $effect(()=>{if(draft){selected=0;confirming=false;preview=-1}})
  let monitor=$state<number>()
  const event=$derived(e.health.programEvent??0)
  const status=$derived(event===monitor||(event>>>2&1023)!==draft?.keycode?0:event&3)
  $effect(()=>{
    if(monitor===undefined)return
    if(!steps||!draft||e.dirty||e.stale){monitor=undefined;return}
    const timer=setInterval(()=>e.poll(),900)
    const stop=setTimeout(()=>monitor=undefined,120000)
    return ()=>{clearInterval(timer);clearTimeout(stop)}
  })
  $effect(()=>{if(draft)monitor=undefined})
  async function test(){
    if(monitor!==undefined){monitor=undefined;return}
    await e.poll()
    monitor=event
  }
  $effect(()=>{
    if(preview<0||!steps)return
    const s=steps[preview]
    if(!s)return
    timeline?.children[preview]?.scrollIntoView({block:'nearest'})
    const timer=setTimeout(()=>preview=preview===steps.length-1?-1:preview+1,
      'pause' in s?s.pause:'text' in s?Math.max(600,30*s.text.length):600)
    return ()=>clearTimeout(timer)
  })
  async function select(i:number){
    selected=i
    preview=-1
    await tick()
    timeline?.children[i]?.scrollIntoView({block:'nearest'})
    text?.focus()
  }
  function add(s:Step,at=steps?.length){
    if(!draft)return
    if(!draft.steps){
      draft.steps=draft.key.length?[{key:draft.key}]:[]
      draft.key=[]
    }
    const i=at??draft.steps.length
    draft.steps.splice(i,0,s)
    select(i)
  }
  function shift(i:number,by:number){
    if(!steps)return
    const [s]=steps.splice(i,1)
    if(by)steps.splice(i+by,0,s)
    const length=steps.length
    if(!length)delete draft!.steps
    select(Math.max(0,Math.min(i+by,length-1)))
  }
  function move(i:number,by:number){
    const key=chord!
    key.splice(i+by,0,...key.splice(i,1))
  }
</script>

<main class="macros">
  <div class="spread intro">
    <h1>Macros</h1>
    <small>{e.snapshot.macros.length} / {limits.slots} slots</small>
    <button class="neutral" disabled={!e.canCreate||!!draft&&!e.savedMacro} onclick={()=>e.chooseMacro()}><Plus size={16}/>New macro</button>
  </div>
  <section aria-label="Saved macros">
    <label class="search"><Search size={16}/><input aria-label="Search macros" type="search" placeholder="Find a macro or key" bind:value={search}/></label>
    {#if !e.canCreate}<small>All slots are in use. Edit a saved macro to reuse it.</small>{/if}
    <div class="library">
      {#each slots as m (m.keycode)}
        <button class="spread" aria-pressed={m.keycode===draft?.keycode} onclick={()=>e.chooseMacro(m.keycode)}>
          <span class="kicker">M{num(m.keycode-limits.minId)}</span>
          <b>{m.name}</b><small>{macroName(m)}</small>
        </button>
      {:else}
        <small>{search?'No matching macros.':'Create a macro to get started.'}</small>
      {/each}
    </div>
  </section>
  {#if draft}
    <section aria-label="Edit macro">
      <div class="spread">
        <h2>{e.savedMacro?'Edit macro':'New macro'}</h2>
        <small>Code {draft.keycode} · {uses} {uses===1?'assignment':'assignments'}</small>
      </div>
      <label>
        <span class="spread">Name <small>{bytes(draft.name)} / {limits.nameBytes} bytes</small></span>
        <input class="name" aria-label="Macro name" aria-invalid={!!e.macroError} type="text" autocomplete="off" bind:this={nameInput} bind:value={draft.name}/>
      </label>
      {#if e.macroError}<small class="error" role="alert">{e.macroError}</small>{/if}
      {#if limits.programBytes}
        <div class="spread">
          <b>{steps?'Sequence':'Add a step'}</b>
          <small>{used} / {limits.programBytes} shared bytes</small>
        </div>
        {#if steps}
          <div class="spread">
            <small>{steps.length} / {limits.steps} steps · {totalPause(steps)} ms paused</small>
            <button class="neutral" disabled={!!e.macroError&&preview<0} onclick={()=>preview=preview<0?0:-1}>{preview<0?'Preview':'Stop preview'}</button>
          </div>
          <div class="timeline" bind:this={timeline}>
            {#each steps as s,i}
              <div class:playing={preview===i} class:chosen={i===selected}>
                <button class="pick" aria-pressed={selected===i} aria-label={'Edit step '+(i+1)} onclick={()=>select(i)}>
                  <span class="number">{num(i)}</span><b>{stepName(s)}</b>
                </button>
                <button disabled={!i} aria-label={'Move step '+(i+1)+' up'} onclick={()=>shift(i,-1)}><ArrowUp size={16}/></button>
                <button disabled={i===steps.length-1} aria-label={'Move step '+(i+1)+' down'} onclick={()=>shift(i,1)}><ArrowDown size={16}/></button>
                <button disabled={steps.length===limits.steps} aria-label={'Duplicate step '+(i+1)} onclick={()=>add($state.snapshot(s),i+1)}><Copy size={16}/></button>
                <button aria-label={'Remove step '+(i+1)} onclick={()=>shift(i,0)}><X size={16}/></button>
              </div>
            {/each}
          </div>
          <small aria-live="polite">{preview<0?'Preview highlights each step without sending input.':'Previewing step '+(preview+1)+' · No input sent'}</small>
        {:else}
          <small>Keep a held key combination, or add steps to play once per press.</small>
        {/if}
        <div class="tools">
          <button class="neutral" disabled={steps?.length===limits.steps} onclick={()=>add({text:''})}><Plus size={14}/>Text</button>
          <button class="neutral" disabled={steps?.length===limits.steps} onclick={()=>add({key:[]})}><Plus size={14}/>Keys</button>
          <button class="neutral" disabled={steps?.length===limits.steps} onclick={()=>add({pause:250})}><Plus size={14}/>Pause</button>
          {#if steps?.length===1&&'key' in steps[0]}
            <button class="neutral" onclick={()=>{draft.key=(steps![0] as {key:number[]}).key;delete draft.steps;preview=-1}}>Use as held chord</button>
          {/if}
        </div>
        {#if step&&'text' in step}
          <label>
            <span class="spread">Text · US English <small>{step.text.length} / {Math.max(0,limits.programBytes-used+step.text.length)} characters</small></span>
            <textarea rows="5" aria-label="Text to type" spellcheck="false" autocomplete="off" bind:this={text} bind:value={step.text}></textarea>
          </label>
          <small>Use a US keyboard layout. Line breaks press Enter. Text is saved in plain text on the deck and in backups. Never store passwords or secrets.</small>
        {:else if step&&'pause' in step}
          <label>Pause in milliseconds
            <input class="name" type="number" min="1" max={limits.maxDelay} bind:value={step.pause}/>
          </label>
          <small>Up to {limits.maxDelay} ms per pause and {limits.totalDelay} ms in total.</small>
        {/if}
      {/if}
      {#if chord}
      <div class="spread">
        <b>Keys pressed together</b><small>{chord.length} / {limits.keys}</small>
      </div>
      <div class="chord">
        {#each chord as code,i}
          <div class="spread">
            <span class="number">{num(i)}</span>
            <b>{keyName(code)}</b>
            <button disabled={i===0} aria-label={'Move '+keyName(code)+' up'} onclick={()=>move(i,-1)}><ArrowUp size={16}/></button>
            <button disabled={i===chord.length-1} aria-label={'Move '+keyName(code)+' down'} onclick={()=>move(i,1)}><ArrowDown size={16}/></button>
            <button aria-label={'Remove '+keyName(code)} onclick={()=>chord.splice(i,1)}><X size={17}/></button>
          </div>
        {:else}
          <small>{steps?'Add keys for this step.':'Empty macros send no keys. Existing assignments stay in place.'}</small>
        {/each}
      </div>
      {#if chord.length===limits.keys}<small>Remove a key to add another.</small>{/if}
      <label class="search"><Search size={16}/><input aria-label="Search macro keys" type="search" placeholder="Add a key by name or code" bind:value={query} oninput={()=>choices?.scrollTo(0,0)}/></label>
      <div class="actions" bind:this={choices}>
        {#each available as code (code)}
          <button disabled={chord.includes(code)||chord.length>=limits.keys}
            aria-label={'Add '+keyName(code)} onclick={()=>chord.push(code)}><span>{keyName(code)}{#if modifierAlias(code)}<small class="alias">{modifierAlias(code)}</small>{/if}</span></button>
        {:else}
          <small class="empty">No matching keyboard keys.</small>
        {/each}
      </div>
      {/if}
      {#if steps}
        {#if !e.savedMacro||e.dirty||!uses}
          <small>Save and assign this macro in Keymap to test with your deck.</small>
        {:else if e.health.programEvent!==undefined}
          <div class="tools">
            <button class="neutral" disabled={e.busy||e.stale} onclick={test}>{monitor===undefined?'Test with deck':'Stop monitoring'}</button>
            {#if monitor!==undefined}
              <b role="status">{['Waiting for deck','Running','Completed','Cancelled'][status]}</b>
              <small>Focus an empty document on your paired computer. Use the assigned control to send input. Press any deck key to cancel playback. Monitoring ends after two minutes.</small>
            {/if}
          </div>
        {/if}
      {/if}
      {#if e.error&&!e.stale&&e.dirty}<small class="error" role="alert">{e.error}</small>{/if}
      <div class="save spread">
        <small aria-live="polite">{e.dirty?'Unsaved edits':e.savedMacro?'Up to date':'New slot'}</small>
        <button class="neutral" disabled={!e.dirty&&!!e.savedMacro||e.busy} onclick={()=>e.undo()}>Discard</button>
        <button class="cta" disabled={!e.dirty||!!e.macroError||e.busy||e.stale}
          onclick={()=>e.save()}>{e.busy?'Saving…':e.error&&!e.stale?'Retry':'Save macro'}</button>
      </div>
      {#if e.savedMacro&&limits.programBytes&&!e.dirty}
        <div class="tools">
          {#if confirming}
            <small>Delete {draft.name} and free {programSize(draft)} bytes?</small>
            <button class="neutral" onclick={()=>confirming=false}>Cancel</button>
            <button class="neutral" disabled={e.busy||e.stale} onclick={()=>e.removeMacro()}>Confirm delete</button>
          {:else}
            <button class="neutral" disabled={!!uses||e.busy||e.stale} onclick={()=>confirming=true}>Delete macro</button>
            {#if uses}<small>Remove assignments first.</small>{/if}
          {/if}
        </div>
      {/if}
    </section>
  {/if}
</main>
<style>
  main.macros{display:grid;grid-template-columns:minmax(0,2fr) minmax(0,3fr);max-width:1020px;gap:20px;align-items:start}
  .intro{grid-column:1/-1;flex-wrap:wrap}
  h1,.chord b{margin-right:auto}
  b{font-weight:600}
  section{display:grid;grid-template-columns:minmax(0,1fr);gap:13px;background:var(--card);border:1px solid var(--edge);border-radius:18px;padding:clamp(16px,2vw,25px)}
  .library,.chord{display:grid;gap:6px;padding:4px;overflow:auto;scrollbar-width:thin}
  .library{max-height:clamp(325px,63vh,680px)}
  .alias{display:block;font-size:11px;color:var(--hint);white-space:normal;line-height:1.2}
  .library button,.chord>div,.search,.name,.actions button{background:var(--bg);border:1px solid var(--edge);border-radius:var(--r)}
  .library button{padding:13px 11px;text-align:left}
  .library button[aria-pressed=true],.library button:hover,.actions button:enabled:hover{background:var(--selected);border-color:var(--accent)}
  .library small{margin-left:auto;text-align:right;overflow-wrap:anywhere}
  .library button,.library b,.library small,.timeline b,.chord b{min-width:0;overflow-wrap:anywhere}
  .library button{display:grid;grid-template-columns:auto minmax(0,1fr);gap:4px 8px}
  .library small{grid-column:2;margin:0;text-align:left;white-space:normal}
  .tools{display:flex;flex-wrap:wrap;align-items:center;gap:6px}
  .tools button{padding:8px 10px}
  .timeline{display:grid;gap:4px;max-height:214px;overflow-y:auto}
  .timeline>div{display:flex;min-width:0;border:1px solid var(--edge);border-radius:var(--r);background:var(--bg)}
  .timeline .chosen{border-color:var(--accent)}
  .timeline .playing{background:var(--selected);color:var(--accent)}
  .timeline button{height:40px;width:36px;flex:none}
  .timeline .pick{min-width:0;flex:1;justify-content:start;padding-left:10px}
  .pick b{overflow:hidden;white-space:nowrap;text-overflow:ellipsis}
  textarea{background:var(--bg);color:inherit;width:100%;padding:10px;border:1px solid var(--edge);border-radius:var(--r);font:inherit;resize:vertical;margin-top:6px}
  .kicker{color:var(--accent)}
  .chord>div{padding:1px 4px 1px 13px;gap:4px}
  .number{margin-right:6px}
  .chord button{width:38px;height:38px;color:var(--hint)}
  .chord button:enabled:hover{color:var(--accent)}
  .actions{height:clamp(138px,21vh,210px);grid-template-columns:repeat(auto-fill,minmax(73px,1fr))}
  .actions button{justify-content:center}
  .name{padding:8px 12px;width:100%;margin-top:5px}
  .error{color:#ffc388}
  .save{background:none}
  @container design (max-width:779px){
    main.macros{grid-template-columns:minmax(0,1fr);gap:14px}
    .library{max-height:166px}
    .name{font-size:16px;scroll-margin-top:100px}
  }
  @container design (max-width:375px){
    .intro small{order:1}
    section{padding:12px}
    .save{flex-wrap:wrap}
    .chord button{width:33px}
  }
</style>
