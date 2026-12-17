<script lang="ts">
  import type {Editor} from './state.svelte'
  import {Locked,stale} from './api'

  let {e,preview}:{e:Editor,preview:(file:File)=>void}=$props()
  type RecordData={time:number,firmware:string,revision:number,layers:number,bytes:ArrayBuffer}
  type Entry={id:IDBValidKey,item?:RecordData}
  const limit=5
  let entries=$state.raw<Entry[]>([])
  let pending=$state.raw<Entry>()
  let busy=$state(false)
  let error=$state('')

  // Check the envelope and CRC locally. Firmware validates all mappings before restore.
  function valid(item:RecordData){
    if(!item||!(item.bytes instanceof ArrayBuffer)||!Number.isSafeInteger(item.time)||
      item.time<=0||item.time>8.64e15||typeof item.firmware!=='string'||
      !/^[\w.\-]{1,32}$/.test(item.firmware))return false
    const view=new DataView(item.bytes)
    const n=view.byteLength
    const word=(i:number)=>view.getUint32(i,true)
    if((n!==4228&&n!==4368&&n!==7520&&n!==7584)||word(0)!==0x31445044||word(4)!==(n===4228?1:n===4368?2:n===7520?3:4)||
      word(8)!==n||word(12)!==item.revision||view.getUint8(16)!==item.layers||
      item.layers<1||item.layers>10)return false
    let crc=-1
    for(let i=0;i<n-4;i++){
      crc^=view.getUint8(i)
      for(let j=0;j<8;j++)crc=(crc>>>1)^((crc&1)?0xedb88320:0)
    }
    return (~crc>>>0)===word(n-4)
  }

  // Insertion and eviction share one transaction. A failed sixth save keeps all five originals.
  async function history(add?:RecordData,remove?:Entry){
    const db=await new Promise<IDBDatabase>((resolve,reject)=>{
      const open=indexedDB.open('deepdeck-history',1)
      open.onupgradeneeded=()=>open.result.createObjectStore('snapshots',{autoIncrement:true})
      open.onsuccess=()=>resolve(open.result)
      open.onerror=()=>reject(open.error)
      open.onblocked=()=>{open.onsuccess=()=>open.result.close();reject()}
    })
    try{
      return await new Promise<Entry[]>((resolve,reject)=>{
        const rows:Entry[]=[]
        const tx=db.transaction('snapshots',add||remove?'readwrite':'readonly')
        tx.onabort=()=>reject(tx.error)
        tx.oncomplete=()=>resolve(rows)
        const store=tx.objectStore('snapshots')
        if(add)store.add(add)
        if(remove)store.delete(remove.id)
        const cursor=store.openCursor(null,'prev')
        cursor.onsuccess=()=>{
          const row=cursor.result
          if(!row)return
          if(rows.length<limit)rows.push({id:row.primaryKey,item:valid(row.value)?row.value:undefined})
          else if(add)row.delete()
          else return
          row.continue()
        }
      })
    }finally{db.close()}
  }

  async function update(add?:RecordData,remove?:Entry){
    if(busy)return
    busy=true
    pending=undefined
    error=''
    try{entries=await history(add,remove)}
    catch(err){
      error=err instanceof DOMException&&err.name==='QuotaExceededError'
        ?'Browser storage is full. Download a backup instead.'
        :'History unavailable. Check browser storage or download a backup.'
    }finally{busy=false}
  }
  function save(){
    e.run(async()=>{
      const {revision,layers,version,profileBytes}=e.health
      const response=await fetch('/api/profile',{cache:'no-store',mode:'same-origin',redirect:'error',signal:AbortSignal.timeout(10000)})
      if(response.status===403)throw new Locked('Sign in to save a snapshot.')
      if(!response.ok)throw Error('Snapshot download failed. Try again.')
      const bytes=await response.arrayBuffer()
      const item={time:Date.now(),firmware:version,revision,layers,bytes}
      if(bytes.byteLength!==profileBytes||!valid(item)){
        if(bytes.byteLength>=16&&new DataView(bytes).getUint32(12,true)!==revision)throw Error(stale)
        throw Error('Invalid profile. No snapshot was saved.')
      }
      await update(item)
    })
  }
  function file(item:RecordData){
    return new File([item.bytes],'DeepDeck-r'+item.revision+'.ddp',{type:'application/octet-stream'})
  }
  function download(item:RecordData){
    const link=document.createElement('a')
    link.download=file(item).name
    link.href=URL.createObjectURL(file(item))
    link.click()
    setTimeout(()=>URL.revokeObjectURL(link.href),10000)
  }
</script>
<details ontoggle={ev=>{if(ev.currentTarget.open)void update();else pending=undefined}}>
  <summary>Snapshot history</summary>
  <p>Keep up to five profiles in this browser at this address. Saving a sixth replaces the oldest. Snapshots contain private mappings and survive sign-out.</p>
  <button class="neutral" disabled={busy||e.busy||e.dirty||e.stale} onclick={save}>Save snapshot</button>
  {#if error}<p role="alert">{error}</p>{/if}
  <small role="status">{busy?'Reading history…':entries.length+' / '+limit+' saved'}</small>
  {#each entries as row (row.id)}
    {@const item=row.item}
    <div class="record">
      {#if item}
        <strong>{new Date(item.time).toLocaleString()}</strong>
        <small>Firmware {item.firmware} · Revision {item.revision} · {item.layers} layers</small>
      {:else}
        <small>Damaged snapshot. Preview unavailable.</small>
      {/if}
      {#if pending===row}
        <p>Delete this snapshot from this browser?</p>
        <button class="small" onclick={()=>pending=undefined}>Cancel</button>
        <button class="small remove" onclick={()=>update(undefined,row)}>Confirm delete</button>
      {:else}
        {#if item}
          <button class="small" disabled={busy||e.dirty||e.stale} onclick={()=>preview(file(item))}>Preview snapshot</button>
          <button class="small" onclick={()=>download(item)}>Download</button>
        {/if}
        <button class="small remove" disabled={busy} onclick={()=>pending=row}>Delete</button>
      {/if}
    </div>
  {/each}
</details>
<style>
  details{width:100%;grid-column:1/-1;border-top:1px solid var(--edge);padding-top:15px}
  summary{cursor:pointer;color:var(--accent);font-weight:600}
  p{margin:10px 0;font-size:14px;color:var(--hint)}
  details>small{margin-left:12px}
  .record{border-top:1px solid var(--edge);margin-top:12px;padding-top:12px}
  .record strong,.record small{display:block;overflow-wrap:anywhere}
  .record button{min-height:40px;margin-right:16px}
  .remove,[role=alert]{color:#ffac9f}
</style>
