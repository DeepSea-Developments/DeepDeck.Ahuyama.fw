<script lang="ts">
  import {Monitor} from '@lucide/svelte'
  import type {Editor} from './state.svelte'
  import {request,stale,Locked,type DisplaySettings,type Health} from './api'
  import {icons,imageData,readArt,unsupported} from './display'
  import Oled from './Oled.svelte'

  let {e}:{e:Editor}=$props()
  let modal:HTMLDialogElement
  let draft=$state<DisplaySettings>()
  let index=$state(0),revision=$state(0),art=$state(false),loading=$state(false)
  let invalid=$state(false)
  let notice=$state(''),bitmap=$state(''),source=$state(''),custom=$state(false),builtin=$state(false)
  let desired:number|undefined, sending:Promise<void>|undefined,previewed=false
  const layer=$derived(e.snapshot.layers[index])
  const staleDraft=$derived(e.stale||e.health.revision!==revision)
  const waiting=$derived(e.busy||loading)
  const write=(body:unknown)=>request<Health>('display','POST',body,revision)

  async function loadArt(stock:boolean){
    const result=await request<{bitmap:string,custom:boolean}>('display'+(stock?'?builtin=1':''))
    source=imageData(result.bitmap)
    invalid=false
    bitmap=''
    builtin=stock
    custom=result.custom
  }
  function open(artwork:boolean){
    e.guard(()=>e.run(async()=>{
      revision=e.health.revision
      index=e.active
      art=artwork
      draft=structuredClone(e.health.display)
      notice=''
      previewed=false
      if(artwork)await loadArt(false)
      modal.showModal()
    }))
  }
  async function choose(file?:File){
    if(!file)return
    notice=''
    loading=true
    try{
      invalid=true
      const bits=await readArt(file)
      source=imageData(bits)
      invalid=false
      bitmap=bits
      builtin=false
    }catch(err){notice=err instanceof Error?err.message:'Could not open this PNG.'}
    finally{loading=false}
  }
  async function restore(){
    loading=true
    notice=''
    try{await loadArt(true)}
    catch(err){notice=err instanceof Error?err.message:'Could not read the original logo.'}
    finally{loading=false}
  }
  function preview(value:number){
    if(!draft||staleDraft||waiting)return
    draft.contrast=value
    desired=value
    if(sending)return
    sending=(async()=>{
      try{
        while(desired!=null){
          const contrast=desired
          desired=undefined
          previewed=true
          await write({op:'preview',contrast})
          notice=''
        }
      }catch(err){
        notice=err instanceof Error?err.message:'Preview failed.'
      }finally{sending=undefined}
    })()
  }
  function finish(save:boolean){
    if(waiting||!draft)return
    const current=draft
    void e.run(async()=>{
      desired=undefined
      await sending
      notice=''
      try{
        if(!save){
          if(previewed&&!staleDraft)await write({op:'preview',contrast:0})
          modal.close()
          return
        }
        if(staleDraft)throw Error(stale)
        const body=art?(builtin?{op:'builtin'}:{op:'artwork',bitmap}):{op:'save',...current}
        const h=await write(body)
        if(h.revision<revision||h.revision>revision+(art?0:1)||!h.display)throw Error(stale)
        if(!art&&(h.display.contrast!==current.contrast||h.display.compact!==current.compact||
          h.display.icons.join()!=current.icons.join()))throw Error(stale)
        e.snapshot={...e.snapshot,health:h}
        modal.close()
        e.message(art?'Startup artwork saved':'OLED settings saved')
      }catch(err){
        if(!save){modal.close();e.message('The preview expires within 20 seconds.');return}
        if(err instanceof Locked||err instanceof Error&&err.message===stale){modal.close();throw err}
        notice=err instanceof Error?err.message:'Could not save display settings.'
      }
    })
  }
</script>

<h2><Monitor size={21}/>OLED display</h2>
<div class="panel"><Oled health={e.health} layer={e.layer} index={e.active}/></div>
<div class="spread">
  <button class="neutral" disabled={e.stale} onclick={()=>open(false)}>Edit dashboard</button>
  <button class="neutral" disabled={e.stale} onclick={()=>open(true)}>Startup logo</button>
</div>
<dialog bind:this={modal} aria-label={art?'Startup logo':'OLED dashboard'} oncancel={ev=>{ev.preventDefault();finish(false)}}>
  {#if draft}
    <div class="content">
      {#if art}
        <h2>Startup logo</h2>
        <div class="panel">
          <img src={source} alt="Monochrome startup preview" width="128" height="64"/>
        </div>
        <p>{builtin?'Restoring both built-in frames.':bitmap?'New artwork. Save to use it on the next startup.':custom?'Current custom artwork.':'Built-in artwork · second frame.'}</p>
        <label>128 × 64 PNG · up to 64 KiB
          <input type="file" accept="image/png" aria-label="Startup PNG" disabled={waiting}
            onchange={ev=>{void choose(ev.currentTarget.files?.[0]);ev.currentTarget.value=''}}/>
        </label>
        <p>Light pixels turn on. Transparent pixels stay dark. The deck stores one 1 KiB bitmap separately from profile backups and undo.</p>
        <div class="spread">
          <a href={source} download="DeepDeck-startup.png">Download PNG</a>
          <button class="small" disabled={waiting||builtin} onclick={restore}>Restore built-in</button>
        </div>
      {:else if layer}
        <h2>OLED dashboard</h2>
        <div class="panel"><Oled health={e.health} {layer} {index} prefs={draft}/></div>
        {#if unsupported(layer)}<p>Unsupported characters ({unsupported(layer)}) appear as ? on the deck.</p>{/if}
        <label>Layout
          <select bind:value={draft.compact}>
            <option value={false}>Key grid</option><option value={true}>Compact</option>
          </select>
        </label>
        <label>Preview layer<select bind:value={index}>
          {#each e.snapshot.layers as l,i}<option value={i}>{l.name}</option>{/each}
        </select></label>
        <label>Layer icon<select bind:value={draft.icons[index]}>
          {#each icons as name,i}<option value={i}>{name}</option>{/each}
        </select></label>
        <label class="brightness">Contrast
          <input type="range" aria-label="OLED contrast" min="10" max="100" step="1" value={draft.contrast}
            style:--pct={(draft.contrast-10)*100/90+'%'} disabled={waiting||staleDraft}
            oninput={ev=>preview(ev.currentTarget.valueAsNumber)}/>
          <output>{draft.contrast}%</output>
        </label>
        <p>Contrast previews on the deck for 20 seconds. Layout and contrast apply to all layers. Change individual key labels in Keymap.</p>
        <button class="small" disabled={waiting} onclick={()=>{draft!.compact=false;draft!.icons.fill(0);preview(80)}}>Restore original dashboard</button>
      {/if}
      {#if notice||staleDraft}<p role="alert">{notice||'Profile changed. Cancel and reopen the preview.'}</p>{/if}
      <div class="spread">
        <button class="neutral" disabled={waiting} onclick={()=>finish(false)}>Cancel</button>
        <button class="cta" disabled={waiting||staleDraft||art&&(!bitmap&&!builtin||invalid)}
          onclick={()=>finish(true)}>{art?'Save logo':'Save display'}</button>
      </div>
    </div>
  {/if}
</dialog>
<style>
  h2{display:flex;align-items:center;gap:9px;font-size:20px}
  h2 :global(svg),a{color:var(--accent)}
  .spread{flex-wrap:wrap}
  .panel{background:#020a13;border:1px solid var(--edge);border-radius:12px;padding:12px;width:100%;max-width:340px;margin:auto}
  img{display:block;width:100%;height:auto;image-rendering:pixelated}
  dialog{width:min(94vw,440px);max-height:92dvh;padding:clamp(14px,4vw,22px);border-radius:18px;background:var(--card);border:1px solid var(--edge);color:var(--ink)}
  dialog::backdrop{background:#010817ba}
  .content{display:grid;grid-template-columns:minmax(0,1fr);gap:14px}
  label,p,a{font-size:14px;line-height:1.5}
  label,p{color:var(--hint)}
  label{display:flex;align-items:center;justify-content:space-between;gap:8px;flex-wrap:wrap}
  select{max-width:100%}
  dialog select{appearance:auto}
  input[type=file]{max-width:100%}
  p[role=alert]{color:#ffce80}
</style>
