<script lang="ts">
  import {Wifi, Monitor, Download, ShieldCheck, Bluetooth, Eye, EyeOff, ChevronDown, Moon, Hand} from '@lucide/svelte'
  import type {Editor} from './state.svelte'
  import Diagnostics from './Diagnostics.svelte'
  import History from './History.svelte'
  import {downloadBackup,wifiValid,request,load} from './api'
  let {e}:{e:Editor}=$props()
  let ssid=$state(''), pass=$state(''), reveal=$state(false)
  let prompt:HTMLDialogElement
  const times=[[0,'Never'],[30,'30 seconds'],[60,'1 minute'],[600,'10 minutes'],[1800,'30 minutes']] as const
  const duration=$derived(times.find(([t])=>t===e.wake.timeout)?.[1]??e.wake.timeout+' seconds')
  const proxy=['localhost','127.0.0.1'].includes(location.hostname)
  let picker:HTMLInputElement
  type Preview={layers:number,macros:number,names:string[],brightness:number,version?:number,revision?:number}
  type Operation='Restore backup'|'Reset mappings'|'Undo last save'
  let confirm:HTMLDialogElement
  let operation=$state<Operation>('Restore backup')
  let preview=$state<Preview>()
  let file=$state<File>()
  let problem=$state('')
  let revision=0
  const blocked=$derived(e.dirty||e.busy||e.stale)
  function begin(op:Operation,source?:File){
    if(blocked)return
    problem=''
    preview=undefined
    revision=e.health.revision
    operation=op
    file=source
    if(op!=='Restore backup'){confirm.showModal();return}
    if(!source)return
    if(![4228,4368,e.health.profileBytes].includes(source.size)){
      problem='Unexpected backup size. Choose a DeepDeck v1, v2 or v3 .ddp file.'
      return
    }
    void e.run(async()=>{
      try{
        preview=await request<Preview>('profile','POST',source,revision)
        confirm.showModal()
      }catch(err){
        if(err instanceof Error&&err.message.includes('400'))problem='Invalid or damaged backup. No changes made.'
        else throw err
      }
    })
  }
  function apply(){
    if(blocked)return
    confirm.close()
    void e.run(async()=>{
      try{
        const result=await (operation==='Restore backup'
          ? request<{saved:boolean}>('profile','PUT',file,revision)
          :operation==='Reset mappings'
            ? request<{saved:boolean}>('layers/restore','PUT',{confirm:true},revision)
            : request<{saved:boolean}>('undo','POST',{},revision))
        if(!result.saved)throw Error('Could not verify this change. Reload the deck.')
      }catch(err){
        if(operation==='Undo last save'&&err instanceof Error&&err.message.includes('400')){
          problem='No earlier profile is available on this deck.'
          return
        }
        throw err
      }
      file=undefined
      preview=undefined
      // Never repeat a write if the response or subsequent reload is lost.
      e.stale=true
      const fresh=await load()
      e.snapshot=fresh
      e.active=fresh.health.layer
      e.undo()
      e.stale=false
      e.message('Profile updated')
    })
  }
  function submit(){
    prompt.close()
    const password=pass
    pass=''
    reveal=false
    e.join(ssid,password)
  }
</script>

<main class="device-panel">
  <div class="spread intro"><div><div class="kicker">Ahuyama</div><h1>Device</h1></div>
    <small><Bluetooth size={16}/> {e.health.bluetooth?'Connected':'Disconnected'}</small>
  </div>
  <section>
    <h2><Wifi size={21}/>Wi-Fi</h2>
    <div class="line"><span>Connection</span><strong><i></i>{e.health.hotspot?'Setup hotspot':'Local network'}</strong></div>
    {#if e.health.network||e.health.hotspot}
      <div class="line"><span>Network</span><b>{e.health.hotspot?'AHUYAMA':e.health.network}</b></div>
    {/if}
    <div class="line"><span>Address</span><b>{e.health.ip||(proxy?'Local preview':location.hostname)}</b></div>
    {#if e.health.rssi!=null}
      <div class="line"><span>Signal</span><b>{e.health.rssi} dBm · Channel {e.health.channel}</b></div>
    {/if}
    {#if e.health.hotspot&&!proxy}
      <form onsubmit={ev=>{ev.preventDefault();prompt.showModal()}}>
        <label>Network name<input type="text" autocomplete="off" required maxlength="31" bind:value={ssid} placeholder="2.4 GHz network"/></label>
        <label>Password<span class="password">
          <input type={reveal?'text':'password'} autocomplete="new-password" required maxlength="63" bind:value={pass} placeholder="8 to 63 bytes"/>
          <button type="button" aria-label={reveal?'Hide password':'Show password'} onclick={()=>reveal=!reveal}>
            {#if reveal}<EyeOff size={17}/>{:else}<Eye size={17}/>{/if}
          </button>
        </span></label>
        {#if e.dirty}<p>Save or discard device edits before connecting.</p>
        {:else if ssid&&pass&&!wifiValid(ssid,pass)}<p>Use 1–31 bytes for the name and 8–63 bytes for the password.</p>{/if}
        <button class="cta" disabled={!wifiValid(ssid,pass)||e.dirty||e.stale}>Connect to Wi-Fi</button>
      </form>
    {:else}
      <details open>
        <summary>Change network <ChevronDown size={16}/></summary>
        {#if e.health.wifiSetupMenu&&!e.health.hotspot}
          <p>On the deck, choose <b>Wi-Fi setup → Start hotspot</b>. The deck restarts and keeps your saved network until you submit a new one.</p>
        {:else if !e.health.hotspot}
          <p>Network changes require setup mode. The deck opens its hotspot on first use or after repeated startup connection failures.</p>
        {/if}
        <p>Join <b>AHUYAMA</b> and open <a href="http://192.168.4.1/">192.168.4.1/</a> to enter the new network details.</p>
      </details>
    {/if}
  </section>
  <section>
    <h2><Monitor size={21}/>Display & wake</h2>
    {#if e.gestureDirty}<p>Save or discard gesture edits first.</p>{/if}
    <label class="line"><span><Moon size={17}/>Sleep after</span>
      {#if e.wake.timeoutEditable}
        <select aria-label="Sleep after" disabled={e.gestureDirty} bind:value={e.wake.timeout}>
          {#if !times.some(([t])=>t===e.wake.timeout)}<option value={e.wake.timeout}>{duration}</option>{/if}
          {#each times as [seconds,name]}<option value={seconds}>{name}</option>{/each}
        </select>
      {:else}<b>{duration}</b>{/if}
    </label>
    {#if !e.wake.timeoutEditable}<p>Change the sleep timer under Screensaver on the deck.</p>{/if}
    {#if e.wake.supported}
      <label class="line"><span><Hand size={17}/>Wake on approach</span><input type="checkbox" role="switch" disabled={e.gestureDirty} bind:checked={e.wake.enabled}/></label>
      <label class="brightness">Threshold
        <input aria-label="Wake threshold" type="range" min={e.wake.min} max={e.wake.max}
          style:--pct={(e.wake.threshold-e.wake.min)/(e.wake.max-e.wake.min)*100+'%'}
          disabled={!e.wake.enabled||e.gestureDirty} bind:value={e.wake.threshold}/>
        <output>{e.wake.threshold}</output>
      </label>
      <p>Lower thresholds detect a hand farther away. A nearby hand typically reads around {e.wake.hand_near}.</p>
      {#if e.wake.enabled&&e.wake.threshold<=e.wake.noise_floor}
        <p class="warn">Sensor noise may wake the deck at this threshold.</p>
      {/if}
    {/if}
    <div class="save spread">
      <small>{e.dirty&&!e.gestureDirty?'Unsaved edits':'Up to date'}</small>
      <button class="neutral" disabled={!e.dirty||e.gestureDirty} onclick={()=>e.undo()}>Discard</button>
      <button disabled={!e.dirty||e.stale||e.gestureDirty} class="cta" onclick={()=>e.save()}>Save wake</button>
    </div>
  </section>
  <section>
    <h2><ShieldCheck size={21}/>Profile backup</h2>
    <p>{e.health.layers} layers · {e.health.macros} macros · Revision {e.health.revision}</p>
    <p>Keep .ddp files private. They include mappings, advanced actions, macros, lighting, gestures and wake settings. Wi-Fi, Bluetooth bonds and approved browsers stay on the deck.</p>
    <div class="backup">
      <button class="neutral" disabled={!e.health.profileBytes||blocked} onclick={()=>e.run(()=>downloadBackup(e.health.profileBytes))}><Download size={16}/>Download backup</button>
      <input hidden type="file" bind:this={picker} aria-label="Backup file" accept=".ddp" onchange={()=>{begin('Restore backup',picker.files?.[0]);picker.value=''}}/>
      <button class="neutral" disabled={blocked} onclick={()=>picker.click()}>Import backup</button>
    </div>
    <History {e} preview={file=>begin('Restore backup',file)}/>
    {#if problem}<p class="warn" role="alert">{problem}</p>{/if}
    <p>The deck retains the previous save across restarts. Each new save replaces that undo slot.</p>
    <div class="backup">
      <button class="neutral" disabled={blocked} onclick={()=>begin('Undo last save')}>Undo last save</button>
      <button class="neutral" disabled={blocked} onclick={()=>begin('Reset mappings')}>Reset mappings</button>
    </div>
  </section>
  {#if e.gestures&&(e.health.gestureOnline!==false||e.gestureDirty)}
    {@const blocked=e.dirty&&!e.gestureDirty}
    <section>
      <h2><Hand size={21}/>Gestures</h2>
      <label class="line">Mode
        <select aria-label="Gesture mode" disabled={blocked} bind:value={e.gestures.compound}>
          <option value={false}>Simple</option><option value={true}>Compound</option>
        </select>
      </label>
      {#if e.gestures.compound}
        <p>Swipe out and back to run the first direction’s action. Left then Right triggers Left. Move your hand away to rearm. Near and Far stay saved but inactive.</p>
        <label class="brightness">Return
          <input aria-label="Return window" type="range" min="300" max="2000" step="100"
            style:--pct={(e.gestures.window-300)/17+'%'} disabled={blocked} bind:value={e.gestures.window}/>
          <output>{e.gestures.window} ms</output>
        </label>
        <label class="brightness">Cooldown
          <input aria-label="Gesture cooldown" type="range" min="100" max="1500" step="100"
            style:--pct={(e.gestures.cooldown-100)/14+'%'} disabled={blocked} bind:value={e.gestures.cooldown}/>
          <output>{e.gestures.cooldown} ms</output>
        </label>
        <label class="line">Show return prompt on deck<input type="checkbox" role="switch" disabled={blocked} bind:checked={e.gestures.feedback}/></label>
      {:else}
        <p>One swipe triggers one action. Use Compound to require a return swipe.</p>
      {/if}
      <label class="line">Sensitivity
        <select disabled={blocked} bind:value={e.gestures.sensitivity}>
          <option value={0}>Low</option><option value={1}>Normal</option><option value={2}>High</option>
        </select>
      </label>
      <p>Applies to all layers. Assign actions in Keymap. Wake on approach works separately.</p>
      {#if blocked}<p>Save or discard wake edits first.</p>{/if}
      <div class="save spread">
        <small>{e.gestureDirty?'Unsaved edits':'Up to date'}</small>
        <button class="neutral" aria-label="Discard gesture edits" disabled={!e.gestureDirty} onclick={()=>e.undo()}>Discard</button>
        <button class="cta" disabled={!e.gestureDirty||e.stale} onclick={()=>e.save()}>Save gestures</button>
      </div>
    </section>
  {/if}
  <section>
    <Diagnostics {e}/>
    <details>
      <summary>Memory &amp; restart <ChevronDown size={16}/></summary>
      <p>Firmware {e.health.version} · {e.health.errors} storage errors</p>
      {#if e.health.uptime!=null}
        <p>Running for {Math.floor(e.health.uptime/60)} min · Reset code {e.health.reset}</p>
        <p>Free heap {e.health.freeHeap} B · Minimum {e.health.lowHeap} B · Largest block {e.health.largest} B</p>
      {/if}
    </details>
    <details>
      <summary>Browser access <ChevronDown size={16}/></summary>
      <p>{e.health.trusted?'Sign out to revoke access for this browser.':'A temporary session lasts 15 minutes.'} To revoke all approvals, hold both knobs and choose <b>Forget browsers → Forget all</b> on the deck.</p>
    </details>
  </section>
  <dialog bind:this={confirm} aria-label={operation}>
    <h2>{operation}?</h2>
    {#if operation==='Reset mappings'}
      <p>Reset all layers, key colors, advanced actions and macros. Keep lighting, display, Wi-Fi and Bluetooth settings.</p>
    {:else if operation==='Undo last save'}
      <p>Replace revision {e.health.revision} with the previous saved profile, including its lighting and wake settings.</p>
    {:else if preview}
      <b>{file?.name}</b>
      <p>DeepDeck v{preview.version??(file?.size===4228?1:2)} · {preview.layers} layers · {preview.macros} macros · {preview.brightness}% brightness</p>
      <p>{preview.names.join(' · ')}</p>
      <p>This replaces your layers, macros, advanced actions, colors, gestures and wake settings. Older backups use this deck’s original advanced actions. Firmware without v3 support needs an older backup.</p>
    {/if}
    <div class="spread"><button class="neutral" onclick={()=>confirm.close()}>Cancel</button>
      <button class="cta" disabled={blocked} onclick={apply}>{operation}</button>
    </div>
  </dialog>
  <dialog bind:this={prompt} aria-label="Confirm network change">
    <h2>Restart and connect?</h2>
    <p>This replaces the saved network with <b>{ssid}</b> and restarts the deck. The setup hotspot will disconnect.</p>
    <div class="spread"><button class="neutral" onclick={()=>prompt.close()}>Cancel</button><button class="cta" onclick={submit}>Save & restart</button></div>
  </dialog>
</main>
<style>
  main.device-panel{grid-template-columns:repeat(2,minmax(0,1fr));gap:20px;max-width:1020px}
  .intro{grid-column:1/-1} dialog b{overflow-wrap:anywhere} .backup{gap:10px}
  .kicker,h2 :global(svg),summary,a,.intro small :global(svg){color:var(--accent)}
  h1{margin-top:6px}
  section,dialog{display:flex;flex-direction:column;gap:18px;padding:clamp(18px,2.3vw,30px);border-radius:18px;background:var(--card);border:1px solid var(--edge);color:var(--ink);min-width:0}
  dialog:not([open]){display:none}
  dialog{width:min(92vw,415px)}
  dialog::backdrop{background:#010817ba}
  h2,.line,.line span,strong,.backup,.intro small,summary{display:flex;align-items:center;gap:9px}
  .backup{flex-direction:row;justify-content:space-between;flex-wrap:wrap}
  h2{font-size:20px}
  .line,summary{justify-content:space-between}
  .line,.brightness,form,p,summary{font-size:14px;color:var(--hint)}
  b,strong{color:var(--ink);overflow-wrap:anywhere;text-align:right;font-weight:550}
  strong{color:var(--live)}
  i{display:block;width:7px;height:7px;border-radius:50%;background:currentColor}
  summary{cursor:pointer;color:var(--accent);font-weight:600}
  details{border-top:1px solid var(--edge);padding-top:16px}
  details[open] :global(svg){rotate:180deg}
  p{line-height:1.55}
  details p{margin-top:10px}
  .save{margin-top:auto;background:transparent}
  .warn{color:#ffce80}
  form,form label{display:grid;gap:10px}
  form input,select{background:var(--bg);border:1px solid var(--edge);border-radius:9px;padding:10px;color:var(--ink)}
  form input{width:100%;font-size:16px}
  .password{position:relative}
  .password input{padding-right:44px}
  .password button{position:absolute;right:0;top:0;height:100%;width:42px}
  input[role=switch]{appearance:none;width:38px;height:22px;background:var(--edge);border-radius:20px;cursor:pointer;margin:0;padding:3px}
  input[role=switch]:checked{background:var(--accent)}
  input[role=switch]:before{content:'';display:block;width:16px;height:16px;background:var(--hint);border-radius:50%}
  input[role=switch]:checked:before{background:var(--bg);translate:16px}
  @container design (max-width:779px){
    main.device-panel{display:grid;grid-template-columns:minmax(0,1fr);gap:15px}
    .intro small{font-size:12px}
    .backup button{width:100%}
    .save small{display:none}
  }
  @container design (max-width:940px){.save small{display:none}.line{font-size:13px}}
</style>
