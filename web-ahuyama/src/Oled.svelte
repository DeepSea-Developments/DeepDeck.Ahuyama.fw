<script lang="ts">
  import {keys,type Layer} from './deck'
  import {parts,paths} from './display'
  import type {Health,DisplaySettings} from './api'
  let {health,layer,index,prefs}:{health:Health,layer:Layer,index:number,prefs?:DisplaySettings}=$props()
  const settings=$derived(prefs??health.display)
  const compact=$derived(settings?.compact)
  const icon=$derived(settings?.icons[index]??0)
</script>
{#snippet label(value:string,x:number,y:number,width:number)}
  {#each parts(value,width) as run}
    {#if run.id}
      <path transform={'translate('+(x+run.left)+' '+(y-6)+')'} d={paths[run.id]} shape-rendering="crispEdges"/>
    {:else}
      <text class:layer-title={width===7} textLength={width*Array.from(run.text).length} lengthAdjust="spacingAndGlyphs"
        x={x+run.left} {y} font-size={width===7?11.5:8} font-weight={width===7?'bold':600}>{run.text}</text>
    {/if}
  {/each}
{/snippet}
<svg viewBox="0 0 128 64" role="img" aria-label={'OLED · '+layer.name}
  style:opacity={settings?.contrast?0.45+0.0055*settings.contrast:1}>
  <g fill="#ffe36a" font-size="8">
    <text x="0" y="10">{health.bluetooth?'BT on':'BT off'}</text>
    <text x="35" y="10">{health.hotspot?'AP ':''}{health.ip||'Wi-Fi offline'}</text>
    <path d="M0 14h128" stroke="#ffe36a"/>
  </g>
  <g fill="#64dfff">
    {#if icon}<path transform={'translate('+(compact?60:0)+' 18)'} d={paths[icon]} shape-rendering="crispEdges"/>{/if}
    {@render label(layer.name,compact?Math.floor((128-7*Array.from(layer.name).length)/2):icon?10:0,compact?43:26,7)}
    {#if compact}
      <text x="0" y="60">Layer {String(index+1).padStart(2,'0')}</text>
    {:else}
      {#each keys(layer) as key,i}
        {@render label(key.name,32*(i%4),35+9*Math.floor(i/4),5)}
      {/each}
    {/if}
  </g>
</svg>
<style>
  svg{display:block;width:100%;font:600 8px Consolas,monospace;text-shadow:none;letter-spacing:normal}
</style>
