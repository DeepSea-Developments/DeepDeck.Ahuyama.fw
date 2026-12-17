<script lang="ts">
  import type {Editor} from './state.svelte'
  import {load,request,stale,Locked} from './api'
  import {keys} from './deck'
  let {e}:{e:Editor}=$props()
  type Rule={id:number,name:string,ms:number,taps:number[][],tap:number,hold:number,action:number,path:number[]}
  type Bank={revision:number,timeout:number,items:Rule[]}
  const kinds=['Tap Dance','Mod-Tap','Leader Key']
  const kindOf=(id:number)=>id>700?2:id>650?1:0
  const position=(n:number)=>String(n+1).padStart(2,'0')
  let modal:HTMLDialogElement
  let bank=$state.raw<Bank>(), draft=$state<Rule>(undefined!), kind=$state(0), warning=$state('')
  let initial=''
  const pos=$derived(e.selection.kind==='key'?e.selection.index:0)
  const active=$derived(e.code>=601&&e.code<=701)
  const rows=$derived(bank?.items.filter(x=>kindOf(x.id)===kind)??[])
  const previous=$derived(rows.find(x=>x.id===draft?.id))
  const choices=$derived(e.catalog.filter(a=>a.code>=4&&(a.code<=164||a.code>=168&&a.code<=174||
    a.code>=224&&a.code<=231||a.code>=500&&a.code<=600)))
  const used=$derived(e.snapshot.layers.flatMap(l=>keys(l).map(k=>k.key_code)))
  const inUse=$derived(!!previous&&used.includes(kind===2?701:previous.id)&&(kind!==2||rows.length===1))
  const blocked=$derived(e.busy||e.stale||bank?.revision!==e.health.revision)
  const problem=$derived.by(()=>{
    if(!draft)return ''
    if(!draft.id)return 'No free slots. Delete an unused action first.'
    if(!draft.name.trim()||new TextEncoder().encode(draft.name).length>12)return 'Enter a name up to 12 bytes.'
    if(kind===0){
      const counts=draft.taps.map(([n])=>n)
      if(counts.some(n=>!Number.isInteger(n)||n<1||n>255))return 'Use tap counts from 1 to 255.'
      if(new Set(counts).size!==counts.length)return 'Each tap count must be unique.'
    }
    if(kind===2){
      if(!draft.path.length)return 'Choose a sequence on the grid.'
      if(rows.some(r=>r.id!==draft.id&&r.path.slice(0,draft.path.length).every((p,i)=>p===draft.path[i])))
        return 'Sequences cannot match or be prefixes of each other.'
    }
    return ''
  })
  function create(k:number,id=0){
    kind=k
    const list=bank!.items.filter(x=>kindOf(x.id)===k)
    const old=list.find(x=>x.id===id)
    let next=601+50*k
    while(list.some(x=>x.id===next)||(k<2&&used.includes(next)))next++
    if(list.length>=[10,15,15][k]||next>[650,700,715][k])next=0
    draft={id:next,name:'',ms:[200,220,bank!.timeout][k],taps:[[1,171],[2,168],[3,169]],
      tap:41,hold:224,action:40,path:[],...structuredClone(old??{})}
    initial=JSON.stringify(draft)
    warning=''
  }
  function leave(){return initial===JSON.stringify(draft)||confirm('Discard unsaved action changes?')}
  function change(k:number,id?:number){
    if(leave())create(k,id??bank!.items.find(x=>kindOf(x.id)===k)?.id)
  }
  function open(){
    e.guard(()=>e.run(async()=>{
      bank=await request<Bank>('behaviors')
      if(bank.revision!==e.health.revision)throw Error(stale)
      const k=active?kindOf(e.code):0
      create(k,active&&k!==2?e.code:bank.items.find(x=>kindOf(x.id)===k)?.id)
      modal.showModal()
    }))
  }
  function write(op:string,assign=false){
    if(blocked)return
    if(op==='delete'&&!confirm('Delete '+previous!.name+' from this profile?'))return
    if(op==='clear'&&!confirm('Remove the advanced action from key '+position(pos)+'?'))return
    const target=assign||op==='clear'?{uuid:e.layer.uuid,pos}:{}
    const {id,name,ms,taps,tap,hold,action,path}=draft
    const change={op,id,name,ms,...(kind===0?{taps}:kind===1?{tap,hold}:{action,path}),...target}
    void e.run(async()=>{
      warning=''
      try{
        const result=await request<{saved:boolean}>('behaviors','POST',change,bank!.revision)
        if(!result.saved)throw Error(stale)
        e.stale=true
        const snapshot=await load()
        e.snapshot=snapshot
        e.active=Math.max(0,snapshot.layers.findIndex(l=>l.uuid===e.layer.uuid))
        e.undo()
        e.stale=false
        modal.close()
        e.message('Advanced actions saved')
      }catch(err){
        warning=err instanceof Error?err.message:'Save failed.'
        if(err instanceof Locked||warning===stale||e.stale){modal.close();e.fail(err)}
      }
    })
  }
</script>
<button class="small" disabled={e.stale} onclick={open}>Advanced actions</button>
<dialog bind:this={modal} aria-label="Advanced actions" oncancel={ev=>{if(e.busy||!leave())ev.preventDefault()}}>
  {#if draft}
    <div class="body">
      <div class="spread">
        <strong>Key {position(pos)} · {e.layer.name}</strong>
        <button class="small" disabled={e.busy} onclick={()=>{if(leave())modal.close()}}>Close</button>
      </div>
      <div class="tabs">
        {#each kinds as name,i}
          <button class="neutral" aria-pressed={kind===i} onclick={()=>change(i)}>{name}</button>
        {/each}
      </div>
      <select aria-label="Saved action" value={previous?.id??0} onchange={ev=>{change(kind,Number(ev.currentTarget.value));ev.currentTarget.value=String(previous?.id??0)}}>
        <option value={0}>+ New {kinds[kind]}</option>
        {#each rows as row}<option value={row.id}>{row.name} · {row.id}</option>{/each}
      </select>
      <label>Name<input maxlength="12" aria-label="Action name" bind:value={draft.name}/></label>
      <label>{['Tap interval','Hold threshold','Leader timeout'][kind]} · {draft.ms} ms
        <input type="range" aria-label="Timing" min={kind===2?300:100} max={[1000,1500,5000][kind]} step="10" bind:value={draft.ms}/>
      </label>
      {#if kind===0}
        <p>Only the final count runs. Unlisted counts do nothing. A different key ends the sequence.</p>
        {#each draft.taps as pair,i}
          <div class="pair">
            <input type="number" min="1" max="255" aria-label={'Tap count '+(i+1)} bind:value={pair[0]}/>
            <select aria-label={'Tap action '+(i+1)} bind:value={pair[1]}>{@render options(pair[1])}</select>
            <button class="small" aria-label={'Remove tap '+(i+1)} disabled={draft.taps.length===1} onclick={()=>draft.taps.splice(i,1)}>Remove</button>
          </div>
        {/each}
        <button class="small" disabled={draft.taps.length===6} onclick={()=>draft.taps.push([draft.taps.length+1,40])}>+ Add count</button>
      {:else if kind===1}
        <p>Pressing another key before the threshold starts the hold immediately and skips the tap.</p>
        <label>Tap<select aria-label="Tap action" bind:value={draft.tap}>{@render options(draft.tap)}</select></label>
        <label>Hold<select aria-label="Hold action" bind:value={draft.hold}>{@render options(draft.hold,true)}</select></label>
      {:else}
        <p>Every Leader Key shares these sequences and timeout. Press the leader again to cancel. Its own position is unavailable in that sequence.</p>
        <div class="pad">
          {#each Array(16) as _,i}
            <button class="neutral" disabled={draft.path.length>=10} aria-label={'Position '+position(i)}
              onclick={()=>draft.path.push(i)}>{position(i)}</button>
          {/each}
        </div>
        <div class="spread"><span>{draft.path.map(position).join(' → ')||'No positions'}</span>
          <button class="small" disabled={!draft.path.length} onclick={()=>draft.path.pop()}>Undo step</button>
        </div>
        <label>Action<select aria-label="Sequence action" bind:value={draft.action}>{@render options(draft.action)}</select></label>
        {#if draft.path.includes(pos)}<p>Choose a different leader position to use this sequence.</p>{/if}
      {/if}
      <p>Editing a saved action changes every key that uses it. {inUse?'Remove its assignments before deleting.':''}</p>
      {#if warning||problem||blocked&&!e.busy}<p role="alert">{warning||problem||'Profile changed. Close and reopen this editor.'}</p>{/if}
      <div class="buttons">
        {#if active}<button class="small" disabled={blocked} onclick={()=>write('clear')}>Unassign key</button>{/if}
        {#if previous}<button class="small" disabled={blocked||inUse} onclick={()=>write('delete')}>Delete action</button>{/if}
        <button class="neutral" disabled={blocked||!!problem} onclick={()=>write(previous?'update':'create')}>Save action</button>
        <button class="cta" disabled={blocked||!!problem||kind===2&&draft.path.includes(pos)}
          onclick={()=>write(previous?'update':'create',true)}>Save & assign</button>
      </div>
    </div>
  {/if}
</dialog>
{#snippet options(code:number,hold=false)}
  {#if !choices.some(a=>a.code===code)}<option value={code}>Code {code}</option>{/if}
  {#each choices as a}
    {#if !hold||a.group==='Keyboard'||a.group==='Function'}<option value={a.code}>{a.name}</option>{/if}
  {/each}
{/snippet}
<style>
  dialog{width:min(94vw,470px);max-height:92dvh;color:var(--ink);background:var(--card);border:1px solid var(--edge);border-radius:18px;padding:clamp(14px,4vw,22px)}
  dialog::backdrop{background:#010817ba}
  .body,label,.pair,.tabs,.pad{display:grid;gap:12px;min-width:0}
  .body{font-size:14px;grid-template-columns:minmax(0,1fr)}
  strong,span{overflow-wrap:anywhere}
  .pair{grid-template-columns:68px minmax(0,1fr) auto}
  select,input{width:100%;border-radius:9px;padding:8px;background:var(--bg);border:1px solid var(--edge);accent-color:var(--accent)}
  dialog select{appearance:auto}
  label,p{color:var(--hint);line-height:1.4}
  p[role=alert]{color:#ffce80}
  .tabs,.pad{grid-template-columns:repeat(3,minmax(0,1fr));gap:6px}
  .pad{grid-template-columns:repeat(4,minmax(0,1fr))}
  .tabs button,.pad button{font-size:13px;padding:5px}
  button[aria-pressed=true]{color:var(--accent);background:var(--selected);border-color:var(--accent)}
  .buttons{display:flex;gap:12px;flex-wrap:wrap;justify-content:flex-end}
</style>
