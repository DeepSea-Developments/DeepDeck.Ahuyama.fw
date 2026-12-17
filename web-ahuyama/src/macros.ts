import {standard, type Action} from './deck'

export type Macro={keycode:number,name:string,key:number[]}
// Phoenix beta 2 decks released before GET /macros advertised its limits.
const defaults={slots:40,keys:12,nameBytes:9,minId:500,maxId:600}
export type Limits=typeof defaults
export type MacroList={macros:Macro[],limits?:Limits}

const validKey=(code:number)=>Number.isInteger(code)&&((code>=4&&code<=164)||(code>=224&&code<=231))
export const bytes=(text:string)=>new TextEncoder().encode(text).length
export const sameMacro=(a:Macro,b:Macro)=>a.keycode===b.keycode&&a.name===b.name&&a.key.join()===b.key.join()
export function macroProblem(m:Macro,limits:Limits){
  if(!m.name.trim())return 'Enter a macro name.'
  if(m.name.trim()!==m.name)return 'Remove spaces at the start or end.'
  if(/[\u0000-\u001f\u007f-\u009f\ud800-\udfff]/u.test(m.name))return 'Remove invalid characters.'
  if(bytes(m.name)>limits.nameBytes)return 'Use up to '+limits.nameBytes+' UTF-8 bytes.'
  if(m.key.length>limits.keys||!m.key.every(validKey))return 'Check the number and type of keys.'
  return ''
}
export function macroData({macros,limits=defaults}:MacroList){
  const catalog:Action[]=[...standard]
  const invalid='Invalid macro data. Check the deck firmware.'
  if(!limits||!Object.keys(defaults).every(k=>Number.isInteger(limits[k as keyof Limits])&&limits[k as keyof Limits]>0)||
    limits.minId>limits.maxId||limits.maxId>65535||!Array.isArray(macros)||macros.length>limits.slots)throw Error(invalid)
  for(const {name,keycode,key} of macros){
    if(typeof name!=='string'||!Number.isInteger(keycode)||keycode<limits.minId||keycode>limits.maxId||
      !Array.isArray(key)||catalog.some(a=>a.code===keycode))throw Error(invalid)
    if(key.at(-1)===0)key.pop() // Legacy terminator
    if(key.length>limits.keys||!key.every(validKey))throw Error(invalid)
    catalog.push({name:name||'Macro '+keycode,code:keycode,group:'Shortcuts',chord:key})
  }
  return {macros,limits,catalog}
}

// A chord accepts keyboard usages only. Keep uncommon keys addressable by HID number.
const names:Record<number,string>={
  47:'[',48:']',49:'\\',50:'#',51:'Semicolon',52:"'",53:'Grave',54:'Comma',56:'Slash',
  71:'Scroll lock',72:'Pause',83:'Num lock',84:'Pad /',85:'Pad *',86:'Pad −',87:'Pad +',
  88:'Pad Enter',99:'Pad .',101:'Menu',103:'Pad =',228:'Right Ctrl',229:'Right Shift',230:'Right Alt',231:'Right Super'
}
for(const a of standard)if(validKey(a.code))names[a.code]=a.name
for(let i=0;i<12;i++)names[104+i]='F'+(13+i)
for(let i=0;i<10;i++)names[89+i]='Pad '+((i+1)%10)
export const keyName=(code:number)=>names[code]||'HID '+code
export const chordName=(key:number[])=>key.map(keyName).join(' + ')||'Empty'
// The BLE keyboard's array descriptor ends at F24, even on older imported profiles
// containing higher usages. Preserve those in saved chords without offering new ones.
export const keyChoices=[224,225,226,227,228,229,230,231,...Array.from({length:112},(_,i)=>i+4)]
