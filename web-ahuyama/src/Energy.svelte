<script lang="ts">
  import type {Editor} from './state.svelte'
  import type {Energy} from './api'
  let {e,value:v}:{e:Editor,value:Energy}=$props()
  const times=$derived([...new Set([0,5,10,15,30,60,120,300,600,900,1800,3600,v.dimSeconds,v.offSeconds])].sort((a,b)=>a-b))
  const duration=(s:number)=>!s?'Never':s%60?s+' sec':s/60+' min'
</script>

<section aria-label="Key feedback and power">
  <div class="spread">
    <h2>Press highlights</h2>
    <label>
      <input type="checkbox" checked={v.highlight} aria-label="Press highlights" onchange={ev=>e.changeEnergy({highlight:ev.currentTarget.checked})}/>
      {v.highlight?'On':'Off'}
    </label>
  </div>
  {#if v.highlight}
    <div class="spread">
      <label class="color"><input type="color" aria-label="Highlight color" value={v.color} oninput={ev=>e.changeEnergy({color:ev.currentTarget.value})}/>{v.color.toUpperCase()}</label>
      <label class="brightness slider">Fade
        <input type="range" min="100" max="3000" step="10" aria-label="Highlight fade" value={v.fadeMs}
          style:--pct={(v.fadeMs-100)/29+'%'} oninput={ev=>e.changeEnergy({fadeMs:ev.currentTarget.valueAsNumber})}/>
        <output>{v.fadeMs} ms</output>
      </label>
    </div>
  {/if}
  <small>{e.light.mode===0?'Choose a lighting effect to see highlights.':'Each press fades back to the current color or animation.'}</small>
  <h2>Idle lighting</h2>
  <div class="times">
    <label>Dim after
      <select aria-label="Dim after" value={v.dimSeconds} onchange={ev=>e.changeEnergy({dimSeconds:Number(ev.currentTarget.value)})}>
        {#each times as t}
          <option value={t} disabled={!!v.offSeconds&&t>=v.offSeconds}>{duration(t)}</option>
        {/each}
      </select>
    </label>
    <label>Turn off after
      <select aria-label="Turn off after" value={v.offSeconds} onchange={ev=>e.changeEnergy({offSeconds:Number(ev.currentTarget.value)})}>
        {#each times as t}
          <option value={t} disabled={!!t&&t<=v.dimSeconds}>{duration(t)}</option>
        {/each}
      </select>
    </label>
  </div>
  {#if v.dimSeconds}
    <label class="brightness slider">Dim to
      <input type="range" aria-label="Dim to" min="1" max="90" value={v.dimPercent}
        style:--pct={(v.dimPercent-1)*100/89+'%'} oninput={ev=>e.changeEnergy({dimPercent:ev.currentTarget.valueAsNumber})}/>
      <output>{v.dimPercent}%</output>
    </label>
    <small>Dimming uses a percentage of each effect’s saved brightness.</small>
  {/if}
  <small>Both timers start after the last input. Keys, knobs and gestures wake the LEDs and still run their actions. Bluetooth and Wi-Fi stay available. Set OLED standby in Device.</small>
</section>

<style>
  section{display:grid;gap:12px;border-top:1px solid var(--edge);padding-top:18px}
  h2{font-size:16px}
  .spread{flex-wrap:wrap;gap:10px}
  label{display:flex;align-items:center;gap:10px;font-size:14px}
  input[type=checkbox]{width:18px;height:18px;accent-color:var(--accent)}
  .color{font-size:12px;font-variant-numeric:tabular-nums}
  input[type=color]{width:36px;height:36px;border:0;padding:0;background:none}
  .slider{flex:1;min-width:min(220px,100%)}
  input[type=range]{flex:1;width:0;min-width:60px;accent-color:var(--accent)}
  output{text-align:right;color:var(--accent);font-variant-numeric:tabular-nums;min-width:65px}
  .times{display:grid;grid-template-columns:1fr 1fr;gap:12px}
  .times label{display:grid;gap:6px}
  .times select{width:100%;appearance:auto;padding:0 10px}
  small{line-height:1.5}
</style>
