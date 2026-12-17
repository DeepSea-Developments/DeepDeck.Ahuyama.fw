<script lang="ts">
  import {Wifi, Monitor, Download, ShieldCheck, Bluetooth, Eye, EyeOff, ChevronDown, Moon, Hand} from '@lucide/svelte'
  import type {Editor} from './state.svelte'
  import {downloadBackup,wifiValid} from './api'
  let {e}:{e:Editor}=$props()
  let ssid=$state(''), pass=$state(''), reveal=$state(false)
  let prompt:HTMLDialogElement
  const times=[[0,'Never'],[30,'30 seconds'],[60,'1 minute'],[600,'10 minutes'],[1800,'30 minutes']] as const
  const duration=$derived(times.find(([t])=>t===e.wake.timeout)?.[1]??e.wake.timeout+' seconds')
  const proxy=['localhost','127.0.0.1'].includes(location.hostname)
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
        {#if e.dirty}<p>Save or discard wake settings before connecting.</p>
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
    <label class="line"><span><Moon size={17}/>Sleep after</span>
      {#if e.wake.timeoutEditable}
        <select aria-label="Sleep after" bind:value={e.wake.timeout}>
          {#if !times.some(([t])=>t===e.wake.timeout)}<option value={e.wake.timeout}>{duration}</option>{/if}
          {#each times as [seconds,name]}<option value={seconds}>{name}</option>{/each}
        </select>
      {:else}<b>{duration}</b>{/if}
    </label>
    {#if !e.wake.timeoutEditable}<p>Change the sleep timer under Screensaver on the deck.</p>{/if}
    {#if e.wake.supported}
      <label class="line"><span><Hand size={17}/>Wake on approach</span><input type="checkbox" role="switch" bind:checked={e.wake.enabled}/></label>
      <label class="brightness">Threshold
        <input aria-label="Wake threshold" type="range" min={e.wake.min} max={e.wake.max}
          style:--pct={(e.wake.threshold-e.wake.min)/(e.wake.max-e.wake.min)*100+'%'}
          disabled={!e.wake.enabled} bind:value={e.wake.threshold}/>
        <output>{e.wake.threshold}</output>
      </label>
      <p>Lower thresholds detect a hand farther away. A nearby hand typically reads around {e.wake.hand_near}.</p>
      {#if e.wake.enabled&&e.wake.threshold<=e.wake.noise_floor}
        <p class="warn">Sensor noise may wake the deck at this threshold.</p>
      {/if}
    {/if}
    <div class="save spread">
      <small>{e.dirty?'Unsaved edits':'Up to date'}</small>
      <button class="neutral" disabled={!e.dirty} onclick={()=>e.undo()}>Discard</button>
      <button disabled={!e.dirty||e.stale} class="cta" onclick={()=>e.save()}>Save wake</button>
    </div>
  </section>
  <section class="backup">
    <div><h2><ShieldCheck size={21}/>Profile backup</h2>
      <p>{e.health.layers} layers · {e.health.macros} shortcuts · Firmware {e.health.version}</p>
    </div>
    <button class="neutral" disabled={!e.health.profileBytes||e.dirty} onclick={()=>e.run(()=>downloadBackup(e.health.profileBytes))}><Download size={16}/>Download backup</button>
  </section>
  <dialog bind:this={prompt} aria-label="Confirm network change">
    <h2>Restart and connect?</h2>
    <p>This replaces the saved network with <b>{ssid}</b> and restarts the deck. The setup hotspot will disconnect.</p>
    <div class="spread"><button class="neutral" onclick={()=>prompt.close()}>Cancel</button><button class="cta" onclick={submit}>Save & restart</button></div>
  </dialog>
</main>
<style>
  main.device-panel{grid-template-columns:repeat(2,minmax(0,1fr));gap:20px;max-width:1020px}
  .intro,.backup{grid-column:1/-1}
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
  details p,.backup p{margin-top:10px}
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
