<script lang="ts">
  import {tick} from 'svelte'
  import {Bluetooth, Cpu, Wifi, Layers, Sun, LayoutGrid, Keyboard, ChevronDown,
    LogOut, RefreshCw, Tag, PencilLine, ArrowRight, Settings, Palette, Command} from '@lucide/svelte'
  import type {Slot} from './deck'
  import {num,type Editor,type Page} from './state.svelte'
  import Hardware from './Hardware.svelte'
  import './ahuyama.css'
  import Inspector from './Inspector.svelte'
  import Lighting from './Lighting.svelte'
  import LayerList from './Layers.svelte'
  import Macros from './Macros.svelte'
  import Device from './Device.svelte'
  import Mark from './Mark.svelte'
  let {editor:e}:{editor:Editor}=$props()
  let root:HTMLElement
  let controls=$state<HTMLElement>()
  let inspector=$state<HTMLElement>()
  async function pick(s:Slot){
    if(e.edit)await activate(s)
    else e.guard(()=>activate(s))
  }
  async function activate(s:Slot){
    e.select(s)
    await tick()
    if(root.clientWidth<780)inspector?.scrollIntoView({block:'start'})
    else if(root.getBoundingClientRect().top<0)window.scrollTo(0,0)
  }
  function back(){controls?.scrollIntoView({block:'start'})}
  function nav(page:Page){e.go(page)}
</script>

{#snippet brand()}
  <button class="logo" aria-label="DeepDeck home" onclick={()=>nav('Home')}>
    <Mark/>
    DeepDeck
  </button>
{/snippet}
{#snippet tabs()}
  <nav aria-label="Pages">
    <button aria-current={e.page==='Home'?'page':undefined} onclick={()=>nav('Home')}><LayoutGrid size={17}/>Home</button>
    <button aria-current={e.edit?'page':undefined} onclick={()=>nav('Keymap')}><Keyboard size={18}/>Keymap</button>
    <button aria-current={e.page==='Macros'?'page':undefined} onclick={()=>nav('Macros')}><Command size={17}/>Macros</button>
    <button aria-current={e.page==='Lighting'?'page':undefined} onclick={()=>nav('Lighting')}><Palette size={17}/>Lighting</button>
    <button aria-current={e.page==='Device'?'page':undefined} onclick={()=>nav('Device')}><Settings size={17}/>Device</button>
  </nav>
{/snippet}
{#snippet syncStatus()}
  <small class="sync-status" role="status" class:failed={e.lightState==='failed'}>
    {e.lightState==='failed'?'Not saved':e.lightState==='syncing'?'Updating…':e.lightState==='saved'?'Saved on deck':'Auto-save on'}
  </small>
{/snippet}
{#snippet levels()}
  <label class="brightness"><Sun size={18}/><span>Brightness</span><input aria-label="Brightness" type="range" min="0" max="100"
    style:--pct={e.brightness+'%'} value={e.brightness} oninput={ev=>e.changeLight({brightness:ev.currentTarget.valueAsNumber})}/><output>{e.brightness}%</output></label>
{/snippet}
{#snippet chooser()}
  <label class="choose"><Layers size={16}/>
    <select aria-label="Layer" value={e.active} onchange={ev=>{
      const n=Number(ev.currentTarget.value);ev.currentTarget.value=String(e.active);e.switchLayer(n)
    }}>
      {#each e.snapshot.layers as l,i}<option value={i}>{l.name}</option>{/each}
    </select><ChevronDown size={14}/>
  </label>
{/snippet}
{#snippet status()}
  <div class="statuses">
    <span><Bluetooth size={17}/>Bluetooth <b>{e.health.bluetooth?'Connected':'Offline'}</b></span>
    <span><Wifi size={17}/>Wi-Fi <b>{e.health.hotspot?'Hotspot':'Network'}</b></span>
    <span><Cpu size={17}/>Firmware <b>{e.health.version}</b></span>
  </div>
{/snippet}
{#snippet bindingsPanel()}
  <section class="editor" bind:this={inspector}>
    <Inspector editor={e} {back}/>
  </section>
{/snippet}
<div class="shell" bind:this={root} style:--brightness={e.brightness/100} inert={e.busy}>
<div class="design ocean" class:editing={e.edit}>
  <header>{@render brand()}{@render tabs()}<div class="online">
    <button aria-label="Reload from deck" title="Reload from deck" onclick={()=>e.guard(()=>e.connect())}><RefreshCw size={16}/></button>
    <button onclick={()=>e.logout()}><LogOut size={16}/>Sign out</button>
  </div></header>
  {#if e.health.recovery||e.health.errors}
    <p class="storage" role="alert">Storage needs attention. Download a profile backup in Device before editing.</p>
  {/if}
  {#if e.page==='Device'}
    <Device {e}/>
  {:else if e.page==='Macros'}
    <Macros {e}/>
  {:else}
  <main class:lighting={e.page==='Lighting'}>
    <section class="bay" bind:this={controls}>
      <div class="spread">
        <span class="kicker">AHUYAMA &nbsp; / &nbsp; {num(e.active)}</span>
        <button class="toggle" aria-pressed={e.legends} onclick={()=>e.legends=!e.legends}><Tag size={14}/>Labels<i></i></button>
      </div>
      <div class="hardware"><Hardware editor={e} {pick}/></div>
      <small>{e.page==='Lighting'?'Illustration · Select a key to edit its color in Keymap':'Select a key or knob to edit its assignment'}</small>
    </section>
    <section class="side">
      {#if e.page==='Lighting'}
        <Lighting {e} {levels} {syncStatus}/>
      {:else if e.edit}
        <div class="spread map-head"><h1>Keymap</h1>{@render chooser()}</div>
        {#if e.active!==e.health.layer}<small role="status">On deck · {e.snapshot.layers[e.health.layer].name}</small>{/if}
        {@render bindingsPanel()}
      {:else}
        <div><div class="kicker">Device overview</div><h1>Ahuyama</h1></div>
        {@render status()}
        <LayerList {e}/>
        <div class="home-levels">{@render levels()}
          {#if e.lightState!=='idle'}{@render syncStatus()}{/if}
        </div>
        <button class="cta launch" onclick={()=>nav('Keymap')}><PencilLine size={17}/>Edit keymap<ArrowRight size={18}/></button>
      {/if}
    </section>
  </main>
  {/if}
</div>

</div>

<style>
  .storage{margin:12px auto;padding:10px 18px;max-width:960px;border-left:3px solid #ffb54a;color:#ffd69a;font-size:14px}
</style>
