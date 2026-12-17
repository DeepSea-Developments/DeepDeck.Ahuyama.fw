export type Effect = {mode:number,brightness:number,color:string,S:number,speed:number}
export type Bank = Effect & {effects:Effect[]}
export type Wake = {supported:boolean,enabled:boolean,threshold:number,timeout:number,
  min:number,max:number,noise_floor:number,hand_near:number,timeoutEditable?:boolean}
export const modes = [
  {id:0,name:'Off',hint:'Turn off all key lighting.'},
  {id:4,name:'Solid',color:true,hint:'Use one color across all 16 keys.'},
  {id:3,name:'Rainbow',speed:true,spectrum:true,hint:'Moving bands of color cross the deck.'},
  {id:2,name:'Progressive',speed:true,spectrum:true,hint:'All keys cycle through the spectrum together.'},
  {id:12,name:'Breathing',color:true,speed:true,hint:'Fade the whole deck in and out.'},
  {id:1,name:'Pulsating',color:true,speed:true,hint:'Press a key on the deck for two pulses.'},
  {id:10,name:'Reactive',color:true,speed:true,hint:'Each key lights up on press and fades away.'},
  {id:11,name:'Ripple',color:true,speed:true,hint:'Press a key to send a ripple across the deck.'},
  {id:13,name:'Wave',speed:true,spectrum:true,hint:'A diagonal wave of color rolls across the keys.'},
  {id:14,name:'Heatmap',speed:true,hint:'Keys warm from blue to red with repeated presses.'},
  {id:9,name:'Layer color',hint:'Mapped keys use the current layer color.'},
  {id:8,name:'Key colors',hint:'Mapped keys use their individual colors.'},
  {id:5,name:'Mapped',color:true,hint:'One color for all assigned keys.'}
]
export function payload(v:Effect){
  const spec=modes.find(m=>m.id===v.mode)
  if(!spec)throw Error('Unknown lighting mode.')
  return {mode:v.mode,brightness:v.brightness,...(spec.color?{color:v.color}:{}),
    ...(spec.speed?{speed:v.speed}:{}),...(spec.spectrum?{S:v.S}:{})}
}
export function currentEffect(v:Effect):Effect{
  return {mode:v.mode,brightness:v.brightness,speed:v.speed,S:v.S,color:v.color}
}
export function sample(v:Effect,i:number,layer:string,key:string,assigned:boolean){
  if([5,8,9].includes(v.mode)&&!assigned)return 'transparent'
  switch(v.mode){
    case 0:return 'transparent'
    case 8:return key==='#000000'?layer:key
    case 9:return layer
    case 14:return 'hsl('+[218,212,200,218,208,158,85,195,198,48,6,55,214,168,94,189][i]+' 96% 62%)'
    case 2:case 3:case 13:{
      const hue=v.mode===2?0:v.mode===3?i*22.5:(i%4+Math.floor(i/4))*45
      return 'hsl('+hue+' '+v.S+'% '+(100-v.S*.45)+'%)'
    }
    default:return v.color
  }
}
