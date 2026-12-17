<script lang="ts">
  import type {Snippet} from 'svelte'
  import {Check,SlidersHorizontal,Droplets,ArrowRight} from '@lucide/svelte'
  import type {Editor} from './state.svelte'
  import {modes,currentEffect} from './lighting'
  import Energy from './Energy.svelte'
  let {e,levels,syncStatus}:{e:Editor,levels:Snippet,syncStatus:Snippet}=$props()
  const available=$derived(modes.filter(m=>(m.id!==5||e.snapshot.led.mode===5)&&e.snapshot.led.effects.some(v=>v.mode===m.id)))
  const spec=$derived(available.find(m=>m.id===e.light.mode)!)
  const speed=$derived(Math.round((255-e.light.speed)*100/254))
  const swatches=['#5bdcff','#19e6aa','#fcd961','#ff894e','#ff526b','#ee77ff','#936dff','#ffffff']
  function select(id:number){
    if(e.light.mode===id)return
    const effect=e.snapshot.led.effects.find(v=>v.mode===id)
    if(effect)e.changeLight(currentEffect(effect))
  }
</script>
<div class="spread">
  <h1>Lighting</h1>
  {@render syncStatus()}
</div>
<div class="modes">
  {#each available as m}
    <button class="mode" aria-pressed={spec.id===m.id} onclick={()=>select(m.id)}>
      <i class={'dot m'+m.id} style:--tone={e.snapshot.led.effects.find(x=>x.mode===m.id)?.color}></i>
      {m.name}
    </button>
  {/each}
</div>
<p class="hint">{spec.hint}</p>
<div class="tuning">
  {#if spec.id!==0}{@render levels()}{/if}
  {#if spec.speed}
    <label class="brightness"><SlidersHorizontal size={17}/><span>Speed</span>
      <input type="range" aria-label="Speed" style:--pct={speed+'%'} value={speed} oninput={ev=>e.changeLight({speed:255-Math.round(ev.currentTarget.valueAsNumber*254/100)})}/>
      <output>{speed}%</output>
    </label>
  {/if}
  {#if spec.spectrum}
    <label class="brightness"><Droplets size={17}/><span>Saturation</span>
      <input type="range" aria-label="Saturation" style:--pct={e.light.S+'%'} value={e.light.S} oninput={ev=>e.changeLight({S:ev.currentTarget.valueAsNumber})}/>
      <output>{e.light.S}%</output>
    </label>
  {/if}
  {#if spec.color}
    <div class="paint">
      <label><input type="color" aria-label="Effect color" value={e.light.color} oninput={ev=>e.changeLight({color:ev.currentTarget.value})}/>{e.light.color.toUpperCase()}</label>
      <div class="swatches">{#each swatches as tone}
        <button aria-label={'Choose '+tone} style:background={tone} onclick={()=>e.changeLight({color:tone})}>
          {#if tone===e.light.color}<Check size={14}/>{/if}
        </button>
      {/each}</div>
    </div>
  {:else if spec.id===9||spec.id===8}
    <button class="palette-link" onclick={()=>e.go('Keymap')}>Edit layer and key colors <ArrowRight size={16}/></button>
  {/if}
</div>
{#if e.energy}<Energy {e} value={e.energy}/>{/if}
<style>
  .modes{display:grid;grid-template-columns:repeat(3,minmax(0,1fr));gap:8px}
  .mode{background:var(--card);border-radius:10px;padding:12px 10px;min-height:46px;justify-content:flex-start;font-size:14px;font-weight:550;border:1px solid var(--edge)}
  .mode:hover,.mode[aria-pressed=true]{color:var(--accent);background:var(--selected);border-color:var(--accent)}
  .dot{width:16px;height:16px;border-radius:50%;background:var(--tone);box-shadow:inset 0 0 0 1px #fff2;flex-shrink:0}
  .m0{background:linear-gradient(135deg,transparent 44%,#95a8bf 46% 54%,transparent 56%);border:1px solid #95a8bf}
  .m2,.m3,.m13{background:conic-gradient(#ff658f,#ffcd49,#6fffc5,#65baff,#cb68ff,#ff658f)}
  .m2{background:linear-gradient(135deg,#37e6fb,#bd68ff)}
  .m13{background:linear-gradient(135deg,#51e8f7,#6b80ff 33%,#d761ff 66%,#ff798d)}
  .m12,.m10{background:radial-gradient(var(--tone),transparent 80%)}
  .m1,.m11{background:repeating-radial-gradient(var(--tone) 0 2px,transparent 2px 4px)}
  .m14{background:linear-gradient(45deg,#398dff,#ffb847,#ff3a40)}
  .m8{border-radius:4px;background:conic-gradient(#ffde77 25%,#87ffbb 25% 50%,#8f91ff 50% 75%,#40d9ff 75%)}
  .m9{border-radius:4px;background:linear-gradient(#85deff 45%,transparent 45% 55%,#4689bd 55%)}
  .hint,.tuning{color:var(--hint);font-size:14px}
  .tuning{display:grid;align-content:start;min-height:132px;gap:8px}
  .hint{min-height:2.8em}
  .swatches{display:flex;gap:7px;flex-wrap:wrap}
  .swatches button{height:24px;width:24px;border-radius:50%;color:#081424}
  .palette-link{justify-self:start;color:var(--accent)}
  @container design (max-width:960px){.modes{grid-template-columns:1fr 1fr}.mode{font-size:13px;padding:9px;min-height:40px}}
  @container design (max-width:375px){.mode{font-size:12px}}
</style>
