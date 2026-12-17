<script lang="ts">
  import {onMount} from 'svelte'
  import {Wifi, Eye, EyeOff, Trash2, ChevronDown} from '@lucide/svelte'
  import {request,wifiValid} from './api'
  import type {Editor} from './state.svelte'
  type Networks={
    current:string, saved:string[], limit:number, hostname:string, effective:string,
    scanning:boolean, scanFailed:boolean, nearby:{ssid:string,rssi:number}[], result:string, setupControl?:boolean
  }
  let {e,onstop}:{e:Editor,onstop?:()=>void}=$props()
  let cancel:HTMLDialogElement
  let lastActivity=0
  function userActivity(){
    if(!e.health.hotspot||!info?.setupControl||Date.now()-lastActivity<30000)return
    lastActivity=Date.now()
    void request('networks','POST',{action:'active'}).catch(()=>{})
  }
  function stop(){
    cancel.close()
    void e.run(async()=>{
      const result=await request<{ok:boolean}>('networks','POST',{action:'stop',confirm:true})
      if(result.ok)onstop?.()
    })
  }
  const proxy=['localhost','127.0.0.1'].includes(location.hostname)
  let info=$state<Networks>(), ssid=$state(''), pass=$state(''), reveal=$state(false)
  let host=$state(''), error=$state(''), name=$state('')
  let action=$state<'try'|'saved'|'forget'>('try')
  let prompt:HTMLDialogElement
  const blocked=$derived(e.busy||e.dirty||e.stale||info?.scanning)
  const full=$derived(info&&info.saved.length>=info.limit&&!info.saved.includes(ssid))
  const validHost=$derived(/^(?=.*[a-z])[a-z0-9](?:[a-z0-9-]{0,14}[a-z0-9])?$/.test(host))
  const active=$derived(!e.health.hotspot&&name===info?.current)
  let timer:number
  let closed=false
  let expanded=$state(false)
  async function refresh(){
    try{
      const next=await request<Networks>('networks')
      if(closed)return
      if(!info){host=next.hostname;expanded=e.health.hotspot}
      info=next
      error=''
      if(next.scanning)timer=window.setTimeout(refresh,800)
    }catch{error='Network status unavailable. Reload the editor to retry.'}
  }
  onMount(()=>{
    if(e.health.wifiNetworks&&!proxy)void refresh()
    return ()=>{closed=true;clearTimeout(timer)}
  })
  function ask(op:typeof action,network:string){
    action=op
    name=network
    prompt.showModal()
  }
  function change(op:'scan'|'rename'|'forget'){
    if(blocked)return
    prompt.close()
    void e.run(async()=>{
      const body=op==='forget'?{ssid:name,confirm:true}:op==='rename'?{hostname:host}:{}
      const result=await request<{ok:boolean,switching?:boolean}>('networks','POST',{action:op,...body})
      if(!result.ok)throw Error('Wi-Fi change was not confirmed.')
      if(result.switching){e.restarting='forgot';return}
      if(op==='rename')e.message('Address updated')
      if(op==='forget')e.message('Network forgotten')
      await refresh()
      if(op==='rename'&&!closed)timer=window.setTimeout(refresh,3000)
    })
  }
  function submit(){
    if(blocked)return
    if(action==='forget'){change('forget');return}
    prompt.close()
    const body=action==='saved'?{ssid:name}:{ssid:name,pass}
    pass=''
    reveal=false
    void e.run(async()=>{
      const result=await request<{testing:boolean}>('connect','POST',body)
      if(!result.testing)throw Error('Check the network status on your deck.')
      e.restarting='testing'
    })
  }
</script>
  <section>
    <h2><Wifi size={21}/>{onstop?'Set up Wi-Fi':'Wi-Fi'}</h2>
    <div class="line"><span>Connection</span><strong><i></i>{e.health.hotspot?'Setup hotspot':'Local network'}</strong></div>
    {#if e.health.network||e.health.hotspot}
      <div class="line"><span>Network</span><b>{e.health.hotspot?'AHUYAMA':e.health.network}</b></div>
    {/if}
    <div class="line"><span>Address</span>
      {#if e.health.ip&&!proxy}<a href={'http://'+e.health.ip+'/'}>{e.health.ip}</a>
      {:else}<b>{e.health.ip||(proxy?'Local preview':location.hostname)}</b>{/if}
    </div>
    {#if e.health.rssi!=null}
      <div class="line"><span>Signal</span><b>{e.health.rssi} dBm · Channel {e.health.channel}</b></div>
    {/if}
    {#if info?.effective}
      <div class="line"><span>Local address</span><a href={'http://'+info.effective+'.local/'}>{info.effective}.local</a></div>
    {/if}
    {#if error}<p class="warn">{error}</p>{/if}
    {#if info}
      {#if e.health.hotspot&&info.setupControl}
        <p>Scan for your 2.4 GHz network or type its name.
          {#if info.saved.length}After three minutes without activity the deck returns to saved Wi-Fi.
          {:else}Setup stays open until you connect or stop it.{/if}
        </p>
      {/if}
      {#if info.result==='rejected'}<p class="warn">The last network test failed. Saved networks are unchanged.</p>
      {:else if info.result==='storage'}<p class="warn">Could not store the new network. The deck restored its previous settings.</p>{/if}
      {#if e.dirty}<p>Save or discard your edits before changing Wi-Fi.</p>{/if}
      <details bind:open={expanded}>
        <summary>Manage networks · {info.saved.length}/{info.limit}<ChevronDown size={16}/></summary>
        <p>At startup the deck tries the last successful choice first, then the others in the order shown.</p>
        {#each info.saved as item}
          <div class="network">
            <b>{item}</b>
            {#if !e.health.hotspot&&item===info.current}<small>Current</small>
            {:else}<button disabled={blocked} onclick={()=>ask('saved',item)}>Connect</button>{/if}
            <button disabled={blocked} aria-label={'Forget '+item} onclick={()=>ask('forget',item)}><Trash2 size={16}/></button>
          </div>
        {/each}
        <form oninput={userActivity} onsubmit={ev=>{ev.preventDefault();ask('try',ssid)}}>
          <button type="button" class="neutral" disabled={blocked} onclick={()=>change('scan')}>{info.scanning?'Scanning…':'Scan nearby networks'}</button>
          {#if info.scanFailed}<p>Scan unavailable. Enter the name below or try again.</p>{/if}
          {#each info.nearby as network}
            <button type="button" class="line" onclick={()=>{ssid=network.ssid;pass='';reveal=false}}>
              <b>{network.ssid}</b><small>{network.rssi} dBm</small>
            </button>
          {/each}
        <label>Network name<input type="text" autocomplete="off" required maxlength="31" bind:value={ssid} placeholder="2.4 GHz network"/></label>
        <label>Password<span class="password">
          <input type={reveal?'text':'password'} autocomplete="new-password" required maxlength="63" bind:value={pass} placeholder="8 to 63 bytes"/>
          <button type="button" aria-label={reveal?'Hide password':'Show password'} onclick={()=>reveal=!reveal}>
            {#if reveal}<EyeOff size={17}/>{:else}<Eye size={17}/>{/if}
          </button>
        </span></label>
          {#if full}<p>Forget a saved network before adding another.</p>
          {:else if ssid&&pass&&!wifiValid(ssid,pass)}<p>Use 1–31 bytes for the name and 8–63 bytes for the password.</p>{/if}
          <p>Use a trusted network. This local editor sends settings over HTTP.</p>
          <button class="cta" disabled={blocked||full||!wifiValid(ssid,pass)}>Connect to Wi-Fi</button>
        </form>
      </details>
      <details>
        <summary>Local address <ChevronDown size={16}/></summary>
        <form onsubmit={ev=>{ev.preventDefault();change('rename')}}>
          <label>Hostname<input type="text" autocomplete="off" spellcheck="false" autocapitalize="none" maxlength="16" bind:value={host}/></label>
          {#if !validHost}<p>Use 1–16 lowercase letters, digits or internal hyphens. Include a letter.</p>{/if}
          <button class="neutral" disabled={blocked||!validHost||host===info.hostname}>Save hostname</button>
        </form>
        <p>Open <b>{info.effective||info.hostname}.local</b> on the same network. Duplicate names get a number. If Windows or your network can’t find it, use the numeric address above. A new address may require a fresh Edit code.</p>
        <button disabled={blocked} onclick={()=>void refresh()}>Refresh address</button>
      </details>
    {/if}
    {#if onstop&&info?.setupControl}
      <button class="neutral" disabled={blocked} onclick={()=>cancel.showModal()}>Stop setup</button>
    {:else}
    <details>
      <summary>Setup hotspot <ChevronDown size={16}/></summary>
      <p>Choose <b>Wi-Fi setup → Start setup</b> on the deck. Scan the QR or join <b>AHUYAMA</b> with the password on the screen. If the setup prompt doesn’t open, visit <a href="http://192.168.4.1/setup">192.168.4.1/setup</a>.</p>
    </details>
    {/if}
  </section>
<dialog bind:this={cancel} aria-label="Confirm stopping setup">
  <h2>Stop setup?</h2>
  <p>{info?.saved.length?'The hotspot will close and the deck will try its saved networks.':'Wi-Fi will turn off. Open Wi-Fi setup on the deck or restart to try again.'}</p>
  <div class="spread"><button class="neutral" onclick={()=>cancel.close()}>Cancel</button>
    <button class="cta" disabled={blocked} onclick={stop}>Stop setup</button>
  </div>
</dialog>
<dialog bind:this={prompt} aria-label="Confirm network change">
  <h2>{action==='forget'?'Forget network?':'Test connection?'}</h2>
  {#if action==='forget'}
    <p>Remove <b>{name}</b> and its password from the deck.
    {#if info?.saved.length===1} The setup hotspot will be the only way to connect.
    {:else if active} The deck will disconnect and try its remaining networks.{/if}</p>
  {:else}
    <p>The deck will disconnect to test <b>{name}</b>. It saves this choice only after getting an IP address. If the test fails, it returns to a saved network or setup hotspot.</p>
  {/if}
  <div class="spread"><button class="neutral" onclick={()=>prompt.close()}>Cancel</button>
    <button class="cta" disabled={blocked} onclick={submit}>{action==='forget'?'Forget':'Test & connect'}</button>
  </div>
</dialog>
<style>
  section,dialog{display:flex;flex-direction:column;gap:16px;padding:clamp(18px,2.3vw,30px);border-radius:18px;background:var(--card);border:1px solid var(--edge);color:var(--ink);min-width:0}
  dialog:not([open]){display:none}
  dialog{width:min(92vw,415px)}
  dialog::backdrop{background:#010817ba}
  h2,.line,summary,.network,strong{display:flex;align-items:center;gap:9px}
  h2{font-size:20px}
  .line,summary{justify-content:space-between}
  .line,form,p,summary,.network{font-size:14px;color:var(--hint)}
  b,strong,a{color:var(--ink);overflow-wrap:anywhere;font-weight:550}
  .line b,.line a{text-align:right}
  strong,small{color:var(--live)}
  i{display:block;width:7px;height:7px;border-radius:50%;background:currentColor}
  summary,button:not(.cta,.neutral),a,h2 :global(svg){color:var(--accent)}
  summary{cursor:pointer;font-weight:600}
  details{border-top:1px solid var(--edge);padding-top:16px}
  details[open] summary :global(svg){rotate:180deg}
  p{line-height:1.55}
  details p,.network,form{margin-top:10px}
  .network b{flex:1;text-align:left}
  .network button{padding:8px}
  .warn{color:#ffce80}
  form,form label{display:grid;gap:10px;grid-template-columns:minmax(0,1fr)}
  form input,form .line{background:var(--bg);border:1px solid var(--edge);border-radius:9px;padding:10px;color:var(--ink);width:100%;font-size:16px}
  form .line b{text-align:left}
  small{white-space:nowrap}
  .password{position:relative}
  .password input{padding-right:44px}
  .password button{position:absolute;right:0;top:0;height:100%;width:42px}
</style>
