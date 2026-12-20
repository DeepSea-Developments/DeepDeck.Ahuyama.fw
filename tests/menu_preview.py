"""Build a native OLED renderer. Check full menus and optionally export raw frames."""
from pathlib import Path
import base64, json, re, subprocess, sys, tempfile

root=Path(__file__).resolve().parents[1]
oled=root/'components/oled'
menu=(root/'components/menu/src/menu.c').read_text()
def labels(name):
    a=menu.split(name+'[] = {',1)[1].split('};',1)[0]
    return re.findall(r'[{]"([^"]+)"',a)+(['Back'] if 'BACK_ROW' in a else [])

names={
    'Settings':labels('m_main_array'),
    'Lighting':labels('m_light_array'),
    'Custom color':['Hue & saturation','RGB','Back'],
    'RGB':['Red 255','Green 255','Blue 255','Save color','Cancel'],
    'Color':['Custom color','Sky','Mint','Gold','Orange','Rose','Pink','Purple','White','Red','Green','Blue','Black','Back'],
    'Ripple Tap':['Speed 100%','Color #FFFFFF','Brightness 100%','Back'],
    'Rainbow':['Speed 100%','Saturation 100%','Brightness 100%','Back'],
    'Key highlight':['Highlight on','Fade 3000ms','Color #FFFFFF','Back'],
    'Idle lights':['Dim after 3600s','Dim to 90%','Off after 3600s','Back'],
    'Display':labels('m_display_array'),
    'Device':labels('m_device_array'),
    'LED effect':re.findall(r'"([^"]+)"',menu.split('char menu_led_mode[',1)[1].split('};',1)[0]),
    'LED level':[n+' %' for n in re.findall(r'X\((\d+)\)',menu.split('#define BRIGHTNESS_LEVELS',1)[1].split('#define X',1)[0])]+['Back'],
    'Timeout':re.findall(r'"([^"]+)"',menu.split('char menu_screensaver_timeout[',1)[1].split('};',1)[0]),
    'Wi-Fi':labels('m_wifi_array'),
    'Sign out all?':labels('m_forget_array'),
    'Bluetooth on':['Disconnect','Active A1B2C3','Saved 112233','Pair new','Turn off','Forget all','Back'],
    'BT on / idle':['Reconnect','Saved A1B2C3','Saved 112233','Pair new','Turn off','Forget all','Back'],
    'BT waiting':['Stop waiting','Saved A1B2C3','Waiting 112233','Pair new','Turn off','Forget all','Back'],
    'Bluetooth off':['Turn on','Back'],
    'Clear hosts?':['Cancel','Forget all'],
    'Active A1B2C3':['Disconnect','Rename','Forget device','Back'],
    'Active 112233':['Disconnect','Rename','Forget device','Back'],
    'Saved 112233':['Connect','Rename','Forget device','Back'],
    'Saved A1B2C3':['Connect','Rename','Forget device','Back'],
    'Waiting A1B2C3':['Connect','Rename','Forget device','Back'],
    'Waiting 112233':['Connect','Rename','Forget device','Back'],
    'Stop setup?':['Cancel','Use saved Wi-Fi'],
}
names['Tap keys']=names['LED effect']
assert names['Settings']==['Lighting','Display','Bluetooth','Wi-Fi','Device','Berlin','Exit','Edit code']
assert len(names['LED level'])==24 and len(names['LED effect'])==14
roster=(root/'components/ble/ble_hosts.inc').read_text()
nicknames=re.findall(r'"([^"]+)"',roster.split('dd_host_names[]={',1)[1].split('};',1)[0])
assert len(nicknames)==len(set(nicknames)) and max(map(len,nicknames))<=8
names['Name A1B2C3']=nicknames+['Back']
names['PC']=['Disconnect','Rename','Forget device','Back']
names['Phone']=['Connect','Rename','Forget device','Back']
frames={}
with tempfile.TemporaryDirectory() as tmp:
    exe=Path(tmp)/'render'
    src=['u8g2_'+s+'.c' for s in 'font fonts setup buffer box hvline ll_hvline intersection line circle d_setup d_memory'.split()]
    src+=['u8x8_'+s+'.c' for s in 'setup display cad byte d_ssd1306_128x64_noname 8x8 gpio'.split()]
    subprocess.run(['gcc','-ffunction-sections','-fdata-sections','-Wl,--gc-sections',
        '-Iinclude','-I../menu/src',str(root/'tests/menu_render.c'),*src,'-o',str(exe)],cwd=oled,check=True)
    def frame(key,title,items,row=0,saved=-1):
        data=subprocess.check_output([exe,title,str(row),str(saved),*items])
        assert len(data)==1024 and any(data[:256]) and any(data[256:])
        frames[key]=base64.b64encode(data).decode()
    for hue in [0,6,60,120,180,191,197,240,300,354,359]:
        for sat in [0,5,50,95,100]:
            frame(f'mix|{hue}|{sat}','Hue / Sat',[str(hue),str(sat)])
    for title,items in names.items():
        if title=='LED level':
            for i,item in enumerate(items[:-1]):
                for j,old in enumerate(items[:-1]):
                    frame(f'{title}|{i}|{j}',title,[item],0,int(old.split()[0]))
            continue
        for i in range(len(items)):
            frame(f'{title}|{i}|-1',title,items,i)
            if title in ['LED effect','Tap keys','Color','Timeout','Name A1B2C3']:
                for j in range(len(items)-1):
                    frame(f'{title}|{i}|{j}',title,items,i,j)
    frame('full','Bluetooth on',['Disconnect','Active A1B2C3']+['Saved FFFFFF']*14+['Turn off','Forget all','Back'],16)
    for label,title,first in [('phone','Bluetooth on','Disconnect'),('laptop','BT waiting','Stop waiting')]:
        entries=[first,'Saved A1B2C3','Active 112233'] if label=='phone' else [first,'Waiting A1B2C3','Saved 112233']
        names[label]=entries+names[title][3:]
        for i in range(len(names[label])):
            frame(f'{label}|{i}|-1',title,names[label],i)
    frame('named','Bluetooth on',['Disconnect','Active PC','Saved Phone','Pair new','Turn off','Forget all','Back'],2)
    frame('long','BT waiting',['Stop waiting','Waiting Laptop 2','Saved Tablet 2','Pair new','Turn off','Forget all','Back'],1)
    frame('empty','Bluetooth on',['Pair new','Turn off','Back'])
    for i in range(10,101,5):
        for saved in range(10,101,5):
            frame(f'display{i}|{saved}','Display',[str(i)+'%'],0,saved)
    for i in range(1,101):
        frame('save'+str(i),'LED brightness',['Saved   '+str(i)+'%'])
        frame('oled'+str(i),'OLED brightness',['Saved   '+str(i)+'%'])
    if len(sys.argv)>1:
        Path(sys.argv[1]).write_text(json.dumps(dict(frames=frames,names=names)))
    print('PASS',len(frames),'OLED renders with title, counter, active and saved row bounds')
