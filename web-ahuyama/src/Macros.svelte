<script lang="ts">
  import {ArrowUp,ArrowDown,X,Plus,Search} from '@lucide/svelte'
  import {keys} from './deck'
  import {bytes,chordName,keyChoices,keyName} from './macros'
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
  const slots=$derived(e.snapshot.macros.filter(m=>matches(m.name+' '+chordName(m.key)+' '+m.keycode,search)))
  const available=$derived(keyChoices.filter(code=>matches(keyName(code)+' '+code,query)))
  function move(i:number,by:number){
    const key=draft!.key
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
    <label class="search"><Search size={16}/><input aria-label="Search macros" type="search" placeholder="Find a name or shortcut" bind:value={search}/></label>
    {#if !e.canCreate}<small>All slots are in use. Edit a saved macro to reuse it.</small>{/if}
    <div class="library">
      {#each slots as m (m.keycode)}
        <button class="spread" aria-pressed={m.keycode===draft?.keycode} onclick={()=>e.chooseMacro(m.keycode)}>
          <span class="kicker">M{num(m.keycode-limits.minId)}</span>
          <b>{m.name}</b><small>{chordName(m.key)}</small>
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
      <div class="spread">
        <b>Keys pressed together</b><small>{draft.key.length} / {limits.keys}</small>
      </div>
      <div class="chord">
        {#each draft.key as code,i}
          <div class="spread">
            <span class="number">{num(i)}</span>
            <b>{keyName(code)}</b>
            <button disabled={i===0} aria-label={'Move '+keyName(code)+' up'} onclick={()=>move(i,-1)}><ArrowUp size={16}/></button>
            <button disabled={i===draft.key.length-1} aria-label={'Move '+keyName(code)+' down'} onclick={()=>move(i,1)}><ArrowDown size={16}/></button>
            <button aria-label={'Remove '+keyName(code)} onclick={()=>draft.key.splice(i,1)}><X size={17}/></button>
          </div>
        {:else}
          <small>Empty macros send no keys. Existing assignments stay in place.</small>
        {/each}
      </div>
      {#if draft.key.length===limits.keys}<small>Remove a key to add another.</small>{/if}
      <label class="search"><Search size={16}/><input aria-label="Search macro keys" type="search" placeholder="Add a key by name or code" bind:value={query} oninput={()=>choices?.scrollTo(0,0)}/></label>
      <div class="actions" bind:this={choices}>
        {#each available as code (code)}
          <button disabled={draft.key.includes(code)||draft.key.length>=limits.keys}
            aria-label={'Add '+keyName(code)} onclick={()=>draft.key.push(code)}>{keyName(code)}</button>
        {:else}
          <small class="empty">No matching keyboard keys.</small>
        {/each}
      </div>
      {#if e.error&&!e.stale&&e.dirty}<small class="error" role="alert">{e.error}</small>{/if}
      <div class="save spread">
        <small aria-live="polite">{e.dirty?'Unsaved edits':e.savedMacro?'Up to date':'New slot'}</small>
        <button class="neutral" disabled={!e.dirty&&!!e.savedMacro||e.busy} onclick={()=>e.undo()}>Discard</button>
        <button class="cta" disabled={!e.dirty||!!e.macroError||e.busy||e.stale}
          onclick={()=>e.save()}>{e.busy?'Saving…':e.error&&!e.stale?'Retry':'Save macro'}</button>
      </div>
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
  .library button,.chord>div,.search,.name,.actions button{background:var(--bg);border:1px solid var(--edge);border-radius:var(--r)}
  .library button{padding:13px 11px;text-align:left}
  .library button[aria-pressed=true],.library button:hover,.actions button:enabled:hover{background:var(--selected);border-color:var(--accent)}
  .library small{margin-left:auto;text-align:right;overflow-wrap:anywhere}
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
