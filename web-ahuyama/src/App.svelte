<script lang="ts">
  import {onMount} from 'svelte'
  import {ArrowRight, RefreshCw} from '@lucide/svelte'
  import {Editor} from './state.svelte'
  import View from './View.svelte'
  import Mark from './Mark.svelte'
  import Wifi from './Wifi.svelte'

  const e=new Editor()
  const setupOrigin=location.pathname==='/setup'||location.hostname==='192.168.4.1'
  let setup=$state(setupOrigin)
  let stopped=$state(false)
  let pin=$state('')
  let remember=$state(false)
  let confirm:HTMLDialogElement
  function login(){
    if(!/^[1-9][0-9]{5}$/.test(pin))return
    e.connect(pin,remember)
    pin=''
  }
  onMount(()=>{
    e.connect()
    const timer=setInterval(()=>e.poll(),12000)
    return ()=>clearInterval(timer)
  })
  $effect(()=>{
    if(e.pending&&!e.locked)confirm.showModal()
    else confirm.close()
  })
</script>
<svelte:window onbeforeunload={ev=>{if(e.dirty)ev.preventDefault()}}/>
<svelte:document onvisibilitychange={()=>document.hidden?e.flushLights():e.poll()}/>
{#if stopped}
  <main class="gate ocean"><section class="rejoin">
    <div class="logo"><Mark/>DeepDeck</div>
    <h1>Setup stopped</h1>
    <p>Check Device info on the deck for the new address. With no saved networks, Wi-Fi stays off until you start setup again or restart the deck.</p>
  </section></main>
{:else if e.restarting}
  <main class="gate ocean"><section class="rejoin">
    <div class="logo"><Mark/>DeepDeck</div>
    {#if e.restarting==='testing'}
      <h1>Checking Wi-Fi</h1>
      <p>The deck saves the network once it gets an IP address. If the test fails, it returns to a saved network or the AHUYAMA hotspot.</p>
    {:else}
      <h1>Network forgotten</h1>
      <p>The deck will try its remaining networks or open the AHUYAMA hotspot.</p>
    {/if}
    <p>On the deck, open Device info and turn to Wi-Fi. Join the network shown and open its IP address. A new address may need a fresh Edit code.</p>
    <button class="cta" onclick={()=>location.reload()}>Retry this address</button>
  </section></main>
{:else if e.locked||!e.snapshot}
  <main class="gate ocean">
    <form onsubmit={ev=>{ev.preventDefault();login()}}>
      <div class="logo"><Mark/>DeepDeck</div>
      <div class="kicker">AHUYAMA</div>
      {#if e.locked}
        <h1>{setupOrigin?'Set up Wi-Fi':'Connect your deck'}</h1>
        {#if setupOrigin}<p>Stay on AHUYAMA even if your phone says there’s no internet. If this window closes, open 192.168.4.1 in your browser.</p>{/if}
        <p>Press the left knob on the setup QR screen or choose <strong>Edit code</strong> on the deck. Enter the six digits shown.</p>
        <label class="code">Edit code
          <input type="text" inputmode="numeric" maxlength="6" pattern={"[1-9][0-9]{5}"} autocomplete="one-time-code"
            placeholder="000000" bind:value={pin} required/>
        </label>
        {#if !setupOrigin&&!['127.0.0.1','localhost'].includes(location.hostname)}
          <label class="remember"><input type="checkbox" bind:checked={remember}/>Remember this browser</label>
        {/if}
        <button class="cta" disabled={e.busy||pin.length!==6}>{e.busy?'Connecting…':'Connect'}<ArrowRight size={18}/></button>
      {:else}
        <h1>{e.busy?'Reading your deck…':'Deck unavailable'}</h1>
        {#if !e.busy}<button type="button" class="cta" onclick={()=>e.connect()}><RefreshCw size={16}/>Retry</button>{/if}
      {/if}
      {#if e.error&&!e.error.startsWith('Enter the Edit')}<p role="alert">{e.error}</p>{/if}
    </form>
  </main>
{:else if setup&&e.health.hotspot}
  <main class="gate ocean">
    <div class="setup">
      <div class="logo"><Mark/>DeepDeck</div>
      <Wifi {e} onstop={()=>{stopped=true;e.stale=true}}/>
      {#if e.error}<p role="alert">{e.error}</p>{/if}
      <button class="neutral" onclick={()=>setup=false}>Open full editor</button>
    </div>
  </main>
{:else}
  <View editor={e}/>
  {#if e.error&&!e.pending&&!(e.page==='Macros'&&e.dirty&&!e.stale)}
    <div class="banner" role="alert">{e.error}
       {#if e.lightState==='failed'&&!e.stale}<button onclick={()=>e.retryLights()}>Retry</button>{/if}
      <button disabled={e.busy} onclick={()=>e.guard(()=>e.connect())}>Reload</button>
      {#if !e.stale&&e.lightState!=='failed'}<button onclick={()=>e.error=''}>Dismiss</button>{/if}
    </div>
  {:else if e.notice}<div class="banner" role="status">{e.notice}</div>{/if}
{/if}
<dialog class="ocean" bind:this={confirm} oncancel={ev=>{ev.preventDefault();if(!e.busy)e.pending=null}}>
  <h2>Save changes?</h2>
  <p>{e.edit?'You edited '+e.layer?.name+'.':e.page==='Macros'?(e.macroError||'You changed a macro.'):e.page==='Device'?'You changed device settings.':'You changed lighting settings.'}</p>
  {#if e.error}<p role="alert">{e.error}</p>{/if}
  <div class="decide">
    <button disabled={e.busy} onclick={()=>e.pending=null}>Cancel</button>
    <button class="neutral" disabled={e.busy} onclick={()=>e.discard()}>Discard</button>
    <button class="cta" disabled={e.busy||e.stale||(e.page==='Macros'&&!!e.macroError)} onclick={()=>e.save()}>Save</button>
  </div>
</dialog>
<style>
  .gate{min-height:100dvh;display:grid;place-items:center;padding:20px;color:var(--ink);background:radial-gradient(ellipse at 32% 20%,#123957,transparent 60%),var(--bg)}
  .rejoin{display:grid;gap:16px;max-width:400px}
  .setup{display:grid;gap:16px;width:min(100%,480px);min-width:0;--r:10px}
  form,dialog{padding:clamp(20px,4vw,36px);width:min(100%,430px);border:1px solid var(--edge);border-radius:20px;color:var(--ink);background:var(--card);--r:10px}
  form{display:grid;gap:18px}
  .logo,.remember,.decide{display:flex;align-items:center;gap:10px}
  .logo{margin-bottom:10px}
  .kicker,.logo :global(svg){color:var(--accent)}
  h1{font-size:clamp(23px,5vw,32px)}
  p,.remember{color:var(--hint);line-height:1.55}
  strong{color:var(--ink)}
  .code{display:grid;gap:7px}
  input[type=text]{background:var(--bg);color:var(--accent);border:1px solid var(--edge);border-radius:10px;letter-spacing:.32em;padding:13px;font:600 26px monospace;text-align:center;width:100%}
  input[type=checkbox]{accent-color:var(--accent);width:18px;height:18px}
  .banner{display:flex;align-items:center;gap:12px;position:fixed;z-index:10;bottom:12px;left:50%;translate:-50% 0;background:#c4f4de;color:#102137;border-radius:12px;padding:12px 16px;width:max-content;max-width:94vw;box-shadow:0 5px 18px #0005;font-size:14px}
  .banner{flex-wrap:wrap}
  .banner button{font-weight:700;text-decoration:underline}
  .banner[role=alert]{background:#ffdfb6}
  p[role=alert]{color:#ffc388}
  dialog{max-width:94vw}
  dialog p{margin:14px 0}
  dialog::backdrop{background:#010817ba}
  .decide{justify-content:flex-end;flex-wrap:wrap}
</style>
