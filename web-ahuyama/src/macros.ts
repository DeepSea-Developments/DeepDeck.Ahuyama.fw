import {standard, type Action} from './deck'

export type Step={text:string}|{pause:number}|{key:number[]}
export type Macro={keycode:number,name:string,key:number[],program?:string,steps?:Step[]}
// Phoenix beta 2 decks released before GET /macros advertised its limits.
const defaults={slots:40,keys:12,nameBytes:9,minId:500,maxId:600,programBytes:0,steps:32,maxDelay:10000,totalDelay:30000}
export type Limits=typeof defaults
export type MacroList={macros:Macro[],limits?:Limits}

const validKey=(code:number)=>Number.isInteger(code)&&((code>=4&&code<=164)||(code>=224&&code<=231))
export const bytes=(text:string)=>new TextEncoder().encode(text).length
export const sameMacro=(a:Macro,b:Macro)=>a.keycode===b.keycode&&a.name===b.name&&a.key.join()===b.key.join()&&JSON.stringify(a.steps)===JSON.stringify(b.steps)
export const totalPause=(steps:Step[])=>steps.reduce((sum,s)=>sum+('pause' in s?s.pause||0:0),0)
export const programSize=(m:Macro)=>(m.steps??[]).reduce((n,s)=>n+3+('text' in s?s.text.length:'key' in s?s.key.length:0),0)
export const otherBytes=(m:Macro,all:Macro[])=>all.reduce((n,a)=>n+(m.keycode===a.keycode?0:programSize(a)),0)

// Compact wire representation shared with program_bank.h. Only supported
// US ASCII enters the encoder, so string lengths correspond to device bytes.
function encode(steps:Step[]){
  return btoa(steps.map(s=>{
    const n='pause' in s?s.pause:'text' in s?s.text.length:s.key.length
    return String.fromCharCode('text' in s?1:'pause' in s?2:3,n&255,n>>8)+
      ('text' in s?s.text:'key' in s?String.fromCharCode(...s.key):'')
  }).join(''))
}
export function macroPayload({keycode,name,key,program,steps}:Macro){
  return {keycode,name,key,program:steps?encode(steps):program?'':undefined}
}
function decode(encoded:string){
  const data=atob(encoded)
  let pos=0
  const steps:Step[]=[]
  while(pos<data.length){
    const type=data.charCodeAt(pos++),n=data.charCodeAt(pos++)+256*data.charCodeAt(pos++)
    if(!n||type<1||type>3||type!==2&&pos+n>data.length)throw Error('Invalid sequence')
    if(type===2){steps.push({pause:n});continue}
    const text=data.slice(pos,pos+n)
    pos+=n
    steps.push(type===1?{text}:{key:[...text].map(c=>c.charCodeAt(0))})
  }
  return steps
}
function sequenceProblem(m:Macro,limits:Limits,others:number){
  if(m.steps){
    if(m.key.length||!m.steps.length||m.steps.length>limits.steps)return 'Check the number of steps.'
    for(const [i,s] of m.steps.entries()){
      const prefix='Step '+(i+1)+' · '
      if('text' in s){
        if(!s.text)return prefix+'Enter some text.'
        if(/[^\t\n\x20-\x7e]/.test(s.text))return prefix+'Use US keyboard characters, tabs and line breaks only.'
      }else if('pause' in s){
        if(!Number.isInteger(s.pause)||s.pause<1||s.pause>limits.maxDelay)return prefix+'Pause must be 1–'+limits.maxDelay+' ms.'
      }else if(!s.key.length||s.key.length>limits.keys||s.key.some(k=>!keyChoices.includes(k))||new Set(s.key).size!==s.key.length)
        return prefix+'Choose a key combination.'
    }
    if(totalPause(m.steps)>limits.totalDelay)return 'Keep total pauses within '+limits.totalDelay+' ms.'
    if(others+programSize(m)>limits.programBytes)return 'Not enough shared space. Shorten the sequence.'
  }
  return ''
}
export function macroProblem(m:Macro,limits:Limits,all:Macro[]){
  if(!m.name.trim())return 'Enter a macro name.'
  if(m.name.trim()!==m.name)return 'Remove spaces at the start or end.'
  if(/[\u0000-\u001f\u007f-\u009f\ud800-\udfff]/u.test(m.name))return 'Remove invalid characters.'
  if(bytes(m.name)>limits.nameBytes)return 'Use up to '+limits.nameBytes+' UTF-8 bytes.'
  if(m.key.length>limits.keys||!m.key.every(validKey))return 'Check the number and type of keys.'
  return sequenceProblem(m,limits,otherBytes(m,all))
}
export function macroData({macros,limits:reported}:MacroList){
  const limits={...defaults,...reported}
  const catalog:Action[]=[...standard]
  const invalid='Invalid macro data. Check the deck firmware.'
  if(reported===null||!Object.keys(defaults).every(k=>Number.isInteger(limits[k as keyof Limits])&&limits[k as keyof Limits]>=(k==='programBytes'?0:1))||
    limits.minId>limits.maxId||limits.maxId>65535||!Array.isArray(macros)||macros.length>limits.slots)throw Error(invalid)
  let used=0
  for(const m of macros){
    const {name,keycode,key,program}=m
    if(typeof name!=='string'||!Number.isInteger(keycode)||keycode<limits.minId||keycode>limits.maxId||
      !Array.isArray(key)||catalog.some(a=>a.code===keycode))throw Error(invalid)
    if(key.at(-1)===0)key.pop() // Legacy terminator
    if(key.length>limits.keys||!key.every(validKey))throw Error(invalid)
    if(program){
      m.steps=decode(program)
      if(sequenceProblem(m,limits,used))throw Error(invalid)
      used+=programSize(m)
    }
    catalog.push({name:name||'Macro '+keycode,code:keycode,group:'Macros',chord:program?undefined:key,program,steps:m.steps})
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
export const stepName=(s:Step)=>'text' in s?s.text||'Text':'pause' in s?(s.pause||0)+' ms':chordName(s.key)
export const macroName=(m:{steps?:Step[],key:number[]})=>m.steps?(m.steps.length===1&&'text' in m.steps[0]?'Text · '+m.steps[0].text.length+' chars':m.steps.length+' steps'):chordName(m.key)
// The BLE keyboard's array descriptor ends at F24, even on older imported profiles
// containing higher usages. Preserve those in saved chords without offering new ones.
export const keyChoices=[224,225,226,227,228,229,230,231,...Array.from({length:112},(_,i)=>i+4)]
