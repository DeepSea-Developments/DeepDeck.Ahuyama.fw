import {
 Copy,
 SkipBack, Play, SkipForward, VolumeX, Volume2, Volume1, Square,
 ArrowLeft, ArrowRight, ArrowDown, ArrowUp, CornerDownLeft, Delete,
 Maximize, Camera, Layers, Command, Home,
} from '@lucide/svelte'

export const groups = ['All', 'Macros', 'Media', 'Keyboard', 'Function', 'Layers', 'Mouse', 'Lights'] as const
type Category = typeof groups[number]
export type Action = {code:number, name:string, group:Category, icon?:typeof Copy, chord?:number[], program?:string, steps?:import('./macros').Step[]}
const actions: Action[] = []
function add(group:Category, code:number, name:string, icon?:typeof Copy, chord?:number[]) {
  actions.push({group,code,name,icon,chord})
}
add('Media',169,'Previous',SkipBack)
add('Media',171,'Play / pause',Play)
add('Media',168,'Next',SkipForward)
add('Media',172,'Mute',VolumeX)
add('Media',173,'Volume up',Volume2)
add('Media',174,'Volume down',Volume1)
add('Media',170,'Stop',Square)
add('Keyboard',80,'Left',ArrowLeft)
add('Keyboard',79,'Right',ArrowRight)
add('Keyboard',81,'Down',ArrowDown)
add('Keyboard',82,'Up',ArrowUp)
add('Keyboard',40,'Enter',CornerDownLeft)
add('Keyboard',42,'Backspace',Delete)
add('Keyboard',74,'Home',Home)
add('Keyboard',70,'Print screen',Camera)
add('Keyboard',227,'Super',Command)
for (const [code,name] of Object.entries({41:'Esc',43:'Tab',44:'Space',45:'Minus',46:'Equals',55:'Period',57:'Caps lock',73:'Insert',75:'Page up',76:'Delete',77:'End',78:'Page down',224:'Ctrl',225:'Shift',226:'Alt'}))
  add('Keyboard',Number(code),name)
Array.from('ABCDEFGHIJKLMNOPQRSTUVWXYZ1234567890').forEach((name,i)=>add('Keyboard',i+4,name))
for (let i=0;i<12;i++) add('Function',58+i,'F'+(i+1),i===10?Maximize:undefined)
for(let i=0;i<12;i++)add('Function',104+i,'F'+(i+13))
for (const [code,name] of Object.entries({
  47:'Left bracket',48:'Right bracket',49:'Backslash',50:'Non-US hash',51:'Semicolon',52:'Quote',
  53:'Grave',54:'Comma',56:'Slash',71:'Scroll lock',72:'Pause',83:'Num lock',84:'Keypad /',
  85:'Keypad *',86:'Keypad -',87:'Keypad +',88:'Keypad Enter',99:'Keypad .',100:'Non-US backslash',
  101:'Application',103:'Keypad =',228:'Right Ctrl',229:'Right Shift',230:'Right Alt',231:'Right Super'
}))add('Keyboard',Number(code),name)
Array.from('1234567890').forEach((n,i)=>add('Keyboard',89+i,'Keypad '+n))
add('Layers',400,'Default layer',Layers)
add('Layers',402,'Next layer',Layers)
add('Layers',401,'Prev layer',Layers)
const mouse=[
  ['Move up','PtrUp'],['Move down','PtrDn'],['Move left','PtrL'],['Move right','PtrR'],
  ['Left click','Left'],['Right click','Right'],['Middle click','Middle'],['Button 4','Btn4'],['Button 5','Btn5'],
  ['Scroll up','WhlUp'],['Scroll down','WhlDn'],['Scroll left','WhlL'],['Scroll right','WhlR'],
  ['Slow pointer','Slow'],['Normal pointer','Normal'],['Fast pointer','Fast']
]
mouse.forEach(([name],i)=>add('Mouse',240+i,name))
const lights=[
  ['Toggle lights','Lights'],['Next effect','NextFX'],['Previous effect','PrevFX'],
  ['Brightness up','Bri +'],['Brightness down','Bri -'],['Effect faster','FastFX'],['Effect slower','SlowFX']
]
lights.forEach(([name],i)=>add('Lights',420+i,name))
add('Keyboard',0,'Unassigned')
// The host layout gives GUI and Alt their platform-specific names.
export function modifierAlias(code:number) {
  if(code===227 || code===231)return '⌘ Command / Windows'
  if(code===226 || code===230)return '⌥ Option'
  return ''
}
export function modifierSearch(code:number) {
  const name=modifierAlias(code)
  if(!name)return ''
  const side=code>=228?'right':'left'
  return code===227 || code===231
    ? name+' GUI Cmd Win '+side+' command '+side+' cmd '+side+' windows '+side+' gui'
    : name+' '+side+' option '+side+' alt'
}
export const standard = actions
export function action(code:number, catalog=standard){return catalog.find(a=>a.code===code) ?? {name:code===701?'Leader Key':code>=601&&code<=650?'Tap Dance '+(code-600):code>650&&code<=700?'Mod-Tap '+(code-650):'Code '+code,group:'Keyboard',code} as Action}
export function label(code:number,catalog:Action[]){
  if(mouse[code-240])return mouse[code-240][1]
  if(lights[code-420])return lights[code-420][1]
  const short:Record<number,string>={0:'Empty',42:'Bksp',70:'PrtSc',75:'PgUp',78:'PgDn',168:'Next',169:'Prev',171:'Play',173:'Vol +',174:'Vol -',401:'Layer-',402:'Layer+'}
  return short[code] ?? trimLabel(action(code,catalog).name)
}
export const knobActions = {single_press:'Press',cw:'Turn right',ccw:'Turn left',double_press:'Double press',long_press:'Long press'}
export type Motion = keyof typeof knobActions
export type Side = 'left'|'right'
export const directions = {up:'Up',down:'Down',left:'Left',right:'Right',near:'Near',far:'Far'}
export type Direction = keyof typeof directions
export const waves = Object.keys(directions) as Direction[]
export type Slot = {kind:'gesture',direction:Direction}|{kind:'key',index:number}|{kind:'knob',side:Side,motion:Motion}
export type Key = {name:string,key_code:number,color:string}
export const rows = ['row0','row1','row2','row3'] as const
export type Layer = Record<typeof rows[number],Key[]> & {
  uuid:string, name:string, active:boolean, layer_color:string,
  gesture_map:Record<Direction,number>, left_encoder_map:Record<Motion,number>,right_encoder_map:Record<Motion,number>
}
export const keys = (layer:Layer)=>rows.flatMap(r=>layer[r])
export const encoder = (layer:Layer,side:Side)=>side==='left'?layer.left_encoder_map:layer.right_encoder_map

export function trimLabel(text:string) {
  let result=''
  for(const ch of text.replaceAll('\0','')){
    if(new TextEncoder().encode(result+ch).length>6)break
    result+=ch
  }
  return result
}
