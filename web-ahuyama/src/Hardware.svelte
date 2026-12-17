<script lang="ts">
  import { keys, type Slot } from './deck'
  import {num, type Editor} from './state.svelte'
  import {sample} from './lighting'
  import Mark from './Mark.svelte'
  let {editor:e,pick}:{editor:Editor,pick:(s:Slot)=>void}=$props()
  const cells=$derived(keys(e.layer))
  const lighting=$derived(e.page==='Lighting')
  const points=[3.5,96.5]
  let zoom:HTMLDialogElement
  let enlarged=$state(false)
</script>

{#snippet oled()}
  <svg viewBox="0 0 128 64" role="img" aria-label={'OLED · '+e.layer.name}>
        <g fill="#ffe36a" font-size="8">
          <text x="0" y="10">{e.health.bluetooth?'BT on':'BT off'}</text>
          <text x="35" y="10">{e.health.hotspot?'AP ':''}{e.health.ip||'Wi-Fi offline'}</text>
          <path d="M0 14h128" stroke="#ffe36a"/>
        </g>
        <g fill="#64dfff">
          <text class="layer-title" textLength={7*Array.from(e.layer.name).length} lengthAdjust="spacingAndGlyphs" x="0" y="26" font-size="11.5" font-weight="bold">{e.layer.name}</text>
          {#each cells as k,i}
            <text textLength={k.name?5*Array.from(k.name).length:undefined} lengthAdjust="spacingAndGlyphs" x={32*(i%4)} y={35+9*Math.floor(i/4)} font-size="8">{k.name}</text>
          {/each}
        </g>
      </svg>
{/snippet}
<dialog bind:this={zoom} aria-label="OLED preview" onclose={()=>enlarged=false}>
  <header><strong>OLED · 128 × 64</strong><button class="small" onclick={()=>zoom.close()}>Close</button></header>
  {#if enlarged}{@render oled()}{/if}
</dialog>

<div class="pcb" aria-label="Ahuyama front panel">
  <div class="plate"></div>
  <svg class="print" viewBox="0 0 460 605" fill="none" aria-hidden="true">
    <g stroke="#e1eefb" stroke-width="1.6" opacity=".88">
      {#each [0,1] as flip}
        <g transform={flip?'translate(460,0) scale(-1,1)':''}>
          {#each [0,1,2,3,4] as index}
            <g transform={'translate(0,'+(190+index*84)+')'}>
              <path d="M-8 74Q19 71 32 45C64-23 1-30 9 6c2 9 19 12 17 0-1-7-9-4-6 1M-10 54C14 50 28 29 18 23c-11-7-8 11-1 5M-6 62Q9 62 20 45Q40 19 17 15Q-2 11 5-7M4 83C12 78 23 76 32 68C36 63 45 60 49 68M10 78C11 98 32 89 24 81Q20 78 18 83M-6 18Q6 46 1 48"/>
              <path d="M5 68C30 57 42 20 31 14M8 66C27 58 43 32 40 7M37 64Q23 52 16 67M3 48Q25 42 23 28"/>
              <circle cx="10" cy="39" r="2"/><circle cx="15" cy="35" r="1"/>
            </g>
          {/each}
        </g>
      {/each}
    </g>
    <g stroke="#51a1bd" stroke-width="1.7" opacity=".39">
      {#each [0,1,2,3,4,5] as i}
        <path transform={'translate('+i*5+',0)'} d="M299 12v32l15 15h15v43l23 23v24h-25M14 153V89l26-26V47M165 179v-38l-20-20V44"/>
      {/each}
    </g>
    <g stroke="#bdd4de" stroke-width="1.2" fill="#203452">
      {#each [0,1] as row}
        <g transform={'translate(321,'+(155+row*18)+')'}>
          <rect width={65-row*13} height="12"/>
          {#each Array(5-row) as _,i}<circle cx={6+i*13} cy="6" r="3" stroke="#dbc4a1"/>{/each}
        </g>
      {/each}
    </g>
  </svg>
  {#each points as x}
    <i class="metal" style:left={x+'%'}></i>
    {#each [2.7,97.3] as y}<i class="screw" style:left={x+'%'} style:top={y+'%'}></i>{/each}
  {/each}
  <div class="antenna"></div><div class="usb"></div>
  <div class="ink"><Mark/><em>DeepDeck</em><small>Ahuyama</small></div>
  <button class="sensor" class:selected={e.edit&&e.selection.kind==='gesture'}
    aria-label="Gesture sensor" title="Edit gestures" onclick={()=>pick({kind:'gesture',direction:'up'})}><i></i><b></b><i></i></button>
  <div class="screen">
    <div class="pins"><i></i><i></i><i></i><i></i></div>
    <button class="glass" title="Enlarge OLED" aria-label="Enlarge OLED" onclick={()=>{enlarged=true;zoom.showModal()}}>{@render oled()}</button>
  </div>
  {#each ['left','right'] as side,i}
    <div class="encoder" class:right={i===1}>
      <i class="led"></i>
      <button class="knob" aria-label={side+' knob'} class:selected={e.edit&&e.selection.kind==='knob'&&e.selection.side===side}
        onclick={()=>pick({kind:'knob',side:i?'right':'left',motion:'single_press'})}></button>
    </div>
  {/each}
  <div class="caps" data-effect={lighting?e.light.mode:-1} style:--period={(800+e.light.speed*28)+'ms'}>
    {#each cells as k,i}
      <button class="key" class:selected={e.edit&&e.selection.kind==='key'&&e.selection.index===i}
        aria-label={'Key '+num(i)+', '+k.name} title={k.name} style:--led={lighting?sample(e.light,i,e.layer.layer_color,k.color,!!k.key_code):(k.color==='#000000'?e.layer.layer_color:k.color)}
        style:--delay={-i*(800+e.light.speed*28)/16+'ms'} style:--light={e.brightness+'%'}
        onclick={()=>pick({kind:'key',index:i})}>
        <i class="stem"></i>
        <span class="face">{#if e.legends}<b>{k.name||'—'}</b>{/if}</span>
      </button>
    {/each}
  </div>
  <span class="credit">Designed with ♥ by DeepSea Developments</span>
</div>
<style>
.pcb{position:relative;container-type:inline-size;width:100%;aspect-ratio:91.88/120.78;isolation:isolate;filter:drop-shadow(0 16px 19px #010a18a6) drop-shadow(0 3px 3px #020712);color:#e1f3ff}
.plate,.print{position:absolute;inset:0;width:100%;height:100%;border-radius:3.6% / 2.74%;pointer-events:none}
.plate{background:linear-gradient(115deg,#104779,#064174 31%,#07335c 97%);border:1px solid #3881a9;box-shadow:0 1.3cqw #02182d,0 1.65cqw #29516c}
.metal,.screw,.knob,.pins i,.led{position:absolute;border-radius:50%;aspect-ratio:1}
.metal{top:2.7%;translate:-50% -50%;width:6.3%;background:radial-gradient(#8c9caa,#b0bfca 60%,#92a6b8);opacity:.9}
.screw{width:4%;translate:-50% -50%;background:radial-gradient(#17191a,#414248 55%,#222426 70%);box-shadow:0 .2cqw .6cqw #001526}
.screw:after{content:'+';position:absolute;inset:0;font:bold 4cqw/1 monospace;text-align:center;color:#101417;transform:rotate(35deg)}
.antenna{position:absolute;top:-.6%;left:14%;width:21%;height:5.8%;background:repeating-linear-gradient(90deg,#121921 0 1.2cqw,#252b32 1.2cqw 1.6cqw);border:.6cqw solid #1a2028;box-shadow:0 .4cqw .4cqw #011c28}
.usb{position:absolute;top:-1.2%;left:47%;width:9%;height:5%;background:linear-gradient(90deg,#647688,#efefef 14%,#8e99a4 71%,#e1e0df);border-radius:.6cqw}
.ink{position:absolute;display:grid;justify-items:center;left:17.5%;top:9%;width:17%;gap:.4cqw;color:#e2edf3}
.ink :global(svg){width:13.4cqw;height:16cqw}
.ink em,.ink small{font:italic bold 3.3cqw/1.06 "Brush Script MT","Segoe Print",Georgia,serif;letter-spacing:-.22cqw;transform:skew(-12deg)}
.ink small{font-size:2.8cqw}
.sensor{position:absolute;left:69.7%;top:8%;width:12%;height:15%;border-radius:1cqw;background:linear-gradient(150deg,#8c375a,#682c56);display:grid;justify-items:center;align-content:space-evenly;box-shadow:0 .7cqw 1cqw #03111c99}
.sensor i{border-radius:50%;width:2.5cqw;aspect-ratio:1;background:#364056;border:.5cqw solid #d7b29a}
.sensor b{width:7.3cqw;height:4cqw;background:#171a25;border:.6cqw solid #34313b;border-radius:.5cqw;box-shadow:0 1.4cqw 0 -.6cqw #cc9e78}
.screen{position:absolute;left:35.4%;top:3.4%;width:32%;height:24%;background:#13366a;border:.3cqw solid #4a73aa;box-shadow:0 1.5cqw 1.5cqw #000a}
.screen:before,.screen:after{content:'';position:absolute;left:3%;width:3.2cqw;height:3.2cqw;border-radius:50%;background:#152c46;box-shadow:0 0 0 .4cqw #9fa8ab,26.1cqw 0 #152c46,26.1cqw 0 0 .4cqw #9fa8ab}
.screen:before{top:3%}.screen:after{bottom:3%}
.pins{display:flex;justify-content:center;gap:1cqw;padding-top:.8cqw}
.pins i{position:static;width:1.7cqw;background:#bfb5a4;box-shadow:inset .2cqw -.4cqw #756752}
.glass{position:absolute;inset:16% -1% 15%;display:grid;align-content:center;background:#020a13;border:.45cqw solid #252e3c;color:#5de3ff;font:600 1.47cqw/1.1 monospace;padding:0 .4cqw;text-shadow:0 0 .8cqw #1bc6ff88}
.glass:after{content:'';position:absolute;top:100%;left:26%;width:48%;height:4.3cqw;background:linear-gradient(90deg,#a77435 4%,#121822 4% 96%,#ab7239 96%)}
.glass{cursor:zoom-in}
.glass svg,dialog svg{display:block;width:100%;font:600 8px Consolas,monospace;text-shadow:none;letter-spacing:normal}
dialog{border:1px solid var(--edge);background:#020a13;color:var(--ink);width:min(92vw,580px);padding:18px;border-radius:16px}
dialog::backdrop{background:#000a}
dialog header{display:flex;align-items:center;justify-content:space-between;margin-bottom:14px}
.sensor{padding:0;gap:0;border:0}
.sensor:hover,.knob:hover{outline:.65cqw solid var(--accent);outline-offset:.45cqw}
.encoder{position:absolute;top:13%;width:19.2%;left:-2.3%;aspect-ratio:1;background:linear-gradient(90deg,transparent 13%,#8a959b 13% 87%,transparent 87%);border-radius:12%;box-shadow:0 1.3cqw 1cqw #021a2a}
.encoder.right{left:auto;right:-2.3%}
.led{width:19%;top:-31%;left:40.5%;border-radius:.5cqw;background:#99ffee;box-shadow:0 0 3cqw #49eacf,inset 0 0 .8cqw #6dcbb8}
.right .led{background:#96daff;box-shadow:0 0 3cqw #4b9cff,inset 0 0 .8cqw #329ccc}
.knob{inset:0;background:repeating-conic-gradient(#f5f5f2 0deg 3deg,#9eaaaf 4deg 6deg);box-shadow:0 1.2cqw 0 #a2a6a8,0 2.1cqw 2cqw #0009}
.knob:before{content:'';position:absolute;inset:5%;border-radius:50%;background:radial-gradient(ellipse at 35% 26%,#fff,#eeefea 64%,#c3c6c6);box-shadow:inset 0 .4cqw .6cqw white,0 .6cqw .9cqw #0003}
.caps{position:absolute;width:83.5%;left:8.25%;top:30.6%;aspect-ratio:1;display:grid;grid-template-columns:repeat(4,minmax(0,1fr));grid-template-rows:repeat(4,minmax(0,1fr));gap:1.25%}
.key{position:relative;border-radius:2cqw;isolation:isolate;box-shadow:0 1.1cqw .35cqw #091c2ada,0 1.3cqw 1.6cqw #000a,inset 0 0 .65cqw #ffffffc4;
  background:conic-gradient(from 43deg,#c4d0d7,#aeb8c1 25%,#8b9eab 26%,#a8bcc6 49%,#d0dce2 50%,#edf1f4 75%,#fafafa 76%,#dee5eb)}
.key:before{content:'';position:absolute;inset:0;border-radius:inherit;background:linear-gradient(150deg,#ffffff7a,transparent 55%),radial-gradient(ellipse at 49% 41%,#ffffffb0 4%,var(--led) 58%,transparent 88%);opacity:var(--light);box-shadow:0 0 2cqw var(--led),inset 0 -1.5cqw 2.3cqw var(--led)}
.face{position:absolute;inset:6% 8% 13%;border:.32cqw solid #ffffffb3;border-radius:1.6cqw;display:grid;place-items:center;background:linear-gradient(130deg,#fff7,#f8ffff3d 55%,#ffffff28);box-shadow:inset 0 0 1.5cqw #fff8,0 .45cqw .4cqw #21364638}
.face b{font-size:clamp(9px,3.25cqw,14px);color:#102137;letter-spacing:-.06cqw;font-weight:700;text-shadow:0 .25cqw #ffffff85}
.stem{width:48%;aspect-ratio:1;background:#ffffff30;box-shadow:0 0 0 .6cqw #ffffff30,inset 0 0 .6cqw #ffffff6e;border-radius:50%}
.stem:before,.stem:after{content:'';position:absolute;top:43%;left:37%;width:26%;height:8%;background:#69748629}
.stem:after{transform:rotate(90deg)}
.credit{position:absolute;bottom:.9%;width:100%;text-align:center;font:italic 2.5cqw Georgia,serif;letter-spacing:.04cqw;color:#cadfee}
.key:hover,.knob:hover{filter:brightness(1.13)}
.selected{outline:.9cqw solid #ffd55c;outline-offset:.45cqw;z-index:1}
.key:focus-visible,.knob:focus-visible{outline:3px solid white;outline-offset:2px;z-index:2}
@media(prefers-reduced-motion:no-preference){
  .caps:is([data-effect="2"],[data-effect="3"],[data-effect="13"]) .key:before{animation:hue var(--period) linear infinite}
  .caps[data-effect="12"] .key:before{animation:fade var(--period) ease-in-out infinite}
  .caps:is([data-effect="1"],[data-effect="10"],[data-effect="11"]) .key:before{animation:fade var(--period) var(--delay) ease-in-out infinite}
}
@keyframes hue{to{filter:hue-rotate(360deg)}}
@keyframes fade{50%{opacity:0}}
</style>
