<script lang="ts">
  import {tick} from 'svelte'
  import {CircleCheck,ArrowUp,ArrowDown,GripVertical} from '@lucide/svelte'
  import {num,type Editor} from './state.svelte'
  import {manageLayer,type LayerOp} from './api'

  let {e}:{e:Editor}=$props()
  const layers=$derived(e.snapshot.layers)
  const limits=$derived(e.snapshot.management)
  const full=$derived(layers.length>=(limits?.limit??10))
  const only=$derived(e.layer.active&&layers.filter(l=>l.active).length===1)
  let editing=$state(false)
  let form=$state<'new'|'duplicate'|'rename'|'delete'>()
  let name=$state('')
  let input=$state<HTMLInputElement>()
  let list=$state<HTMLDivElement>()
  // Keep the selected row visible within the desktop layer list without moving the page.
  $effect(()=>{
    const i=e.active
    if(list&&list.scrollHeight>list.clientHeight){
      const item=list.children[i] as HTMLButtonElement
      const top=item.getBoundingClientRect().top-list.getBoundingClientRect().top
      list.scrollTop+=top<0?top:Math.max(0,top+item.offsetHeight-list.clientHeight)
    }
  })
  let drag=$state(-1)
  let target=$state(-1)
  const size=(s:string)=>new TextEncoder().encode(s).length
  const trimmed=$derived(name.trim())
  const invalid=$derived(!trimmed?'Enter a name.':
    /[\x00-\x1f\x7f]/.test(name)?'Use printable characters.':
    size(trimmed)>(limits?.nameBytes??14)?'Name too long.':
    layers.some(l=>l.name.toLowerCase()===trimmed.toLowerCase())?'Choose a different name.':'')
  const titles={new:'New layer',duplicate:'Duplicate layer',rename:'Rename layer',delete:'Delete layer'}

  async function begin(op:typeof form){
    form=op
    name=op==='rename'?e.layer.name:''
    await tick()
    if(op!=='delete')input?.select()
  }
  function act(op:LayerOp,i=e.active,to?:number){
    if(e.stale||e.busy||e.dirty)return
    e.run(async()=>{
      const result=await manageLayer(e.snapshot,i,op,trimmed,to)
      e.snapshot=result.snapshot
      e.active=result.active
      e.undo()
      form=undefined
      e.message(op==='switch'?'On deck · '+layers[e.health.layer].name:'Layers saved')
    })
  }
  function move(i:number,to:number){
    if(i!==to&&i>=0&&to>=0&&to<layers.length)act('move',i,to)
  }
</script>

<div class="stack">
  <div class="spread heading">
    <h2>Layers <small>{layers.length} / {limits?.limit??10}</small></h2>
    {#if limits}
      <button class="small" aria-expanded={editing} onclick={()=>{editing=!editing;form=undefined}}>
        {editing?'Done':'Manage layers'}
      </button>
    {/if}
  </div>
  <div class="layers" bind:this={list}>
    {#each layers as l,i (l.uuid)}
      <button aria-pressed={e.active===i} disabled={!!form}
        onclick={()=>e.switchLayer(i)}
        draggable={editing&&!form&&!e.dirty}
        ondragstart={ev=>{drag=i;ev.dataTransfer?.setData('text/plain',l.uuid)}}
        ondragover={ev=>{if(drag>=0){ev.preventDefault();target=i}}}
        ondrop={ev=>{ev.preventDefault();move(drag,i);drag=target=-1}}
        ondragend={()=>drag=target=-1}
        class:over={target===i&&drag!==i}>
        {#if editing}<GripVertical size={16}/>{/if}
        <span class="layericon" style:--paint={l.layer_color}>{num(i)}</span>
        <span class="layer-name">{l.name}</span>
        {#if i===e.health.layer}<span class="on">On deck <CircleCheck size={17}/></span>
        {:else}<span class="muted">{!l.active?'Disabled':i===e.active?'Viewing':''}</span>{/if}
      </button>
    {/each}
  </div>

  {#if editing&&limits}
    <div class="tools">
      {#if form}
        <form onsubmit={ev=>{ev.preventDefault();if(form&&(form==='delete'||!invalid))act(form)}}>
          <strong>{titles[form]}</strong>
          {#if form==='delete'}
            <p>Delete “{e.layer.name}” and its assignments?{e.health.layer===e.active?' The deck will switch to the first enabled layer.':''}</p>
          {:else}
            <input aria-label="Layer name" placeholder="Layer name" bind:this={input} bind:value={name} autocomplete="off"/>
            <div class="spread">
              <small>{invalid}</small>
              <small>{size(trimmed)} / {limits.nameBytes} bytes</small>
            </div>
          {/if}
          <div class="actions-row">
            <button type="button" class="neutral" onclick={()=>form=undefined}>Cancel</button>
            <button class="cta" class:danger={form==='delete'} disabled={e.stale||e.dirty||(form!=='delete'&&!!invalid)}>
              {form==='delete'?'Confirm delete':form==='rename'?'Save name':'Create layer'}
            </button>
          </div>
        </form>
      {:else}
        <div class="spread">
          <strong>{e.layer.name}</strong>
          <div class="step">
            <button aria-label="Move layer up" disabled={e.active===0||e.dirty} onclick={()=>move(e.active,e.active-1)}><ArrowUp size={17}/></button>
            <button aria-label="Move layer down" disabled={e.active===layers.length-1||e.dirty} onclick={()=>move(e.active,e.active+1)}><ArrowDown size={17}/></button>
          </div>
        </div>
        <div class="actions-row">
          <button class="neutral" disabled={full} onclick={()=>begin('new')}>New layer</button>
          <button class="neutral" disabled={full} onclick={()=>begin('duplicate')}>Duplicate</button>
          <button class="neutral" onclick={()=>begin('rename')}>Rename</button>
          <button class="neutral" disabled={only||e.dirty} onclick={()=>act(e.layer.active?'disable':'enable')}>{e.layer.active?'Disable':'Enable'}</button>
          <button class="neutral remove" disabled={only} onclick={()=>begin('delete')}>Delete</button>
        </div>
        {#if full}<small>All slots are full. Delete a layer to free a slot.</small>{/if}
        {#if only}<small>Keep at least one layer enabled.</small>{/if}
      {/if}
    </div>
  {/if}
  {#if limits&&!form&&e.active!==e.health.layer&&e.layer.active}
    <button class="neutral switch" disabled={e.stale||e.dirty} onclick={()=>act('switch')}>Switch on deck</button>
  {/if}
</div>
<style>
  .heading{margin-bottom:10px}
  .heading h2{margin:0}
  .heading button{min-height:34px}
  .layers{grid-template-columns:minmax(0,1fr)}
  .layers button[draggable=true]{cursor:grab}
  .layers button.over{border-color:var(--live);box-shadow:inset 0 0 0 1px var(--live)}
  .tools,form{display:grid;gap:10px;min-width:0}
  .tools{background:var(--card);border:1px solid var(--edge);border-radius:var(--r);padding:12px;margin-top:10px}
  .tools strong,.tools p{overflow-wrap:anywhere}
  .step{flex-shrink:0}
  .step button{width:40px;height:38px}
  .actions-row{display:flex;gap:7px;flex-wrap:wrap}
  .actions-row button{flex:1 auto;min-height:40px;padding-inline:11px}
  .remove{color:#ffafaf}
  .danger{background:#ffafaf}
  .switch{width:100%;margin-top:10px;color:var(--accent)}
  input{width:100%;border-radius:8px;background:var(--bg);border:1px solid var(--edge);padding:10px;font-size:16px}
</style>
