// DRGTestKit launches an isolated profile. Equip the OC before mission travel.
(function prepare(){

 const lobby=local(rig);
 if(!lobby){setTimeout(prepare,150);return;}
 const base='/Game/WeaponsNTools/MicrowaveGun/';
 const cls=load(base+'WPN_MicrowaveGun.WPN_MicrowaveGun_C');
 const oc=load(base+'Overclocks/OC_SinusoidalAmplifierV2.OC_SinusoidalAmplifierV2','OverclockUpgrade');
 call(oc,'EquipUpgrade',cls,call(lobby.pawn,'GetPlayerState'));
 log('loadout',{pawn:name(lobby.pawn),oc:name(oc)});
})();

async function scenario(ctx){
 const inv=get(ctx.peer.pawn,'InventoryComponent');
 const gun=call(inv,'GetItem',1);
 const ctrl=actors('InitCave_C').find(x=>name(x.GetClass()).includes('SinusoidalAmplifierIndicator'));
 assert(name(ctrl)&&name(gun)?.startsWith('WPN_MicrowaveGun_C'),'local Wave Cooker',name(gun));
 assert(name(get(gun,'ImpactParticleTerrain')).endsWith('_Sinusoidal')===true,'weapon variant',name(gun));
 const left=get(ctrl,'LeftPulse'),right=get(ctrl,'RightPulse');
 assert(name(left)&&name(right)&&name(get(ctrl,'PulseWeapon'))===name(gun),'both sides bound',name(gun));
 const initial=[name(left),name(right)].sort();
 assert(initial.every(id=>id?.includes('HUD_Crosshair_MicrowaveGun_C_')&&id.includes('.WidgetTree.')),'original widgets',initial);
 const drivers=actors('InitCave_C').map(x=>name(x.GetClass()));
 log('activeMods',{drivers});
 if((cfg.install.Host.paks||[]).some(p=>p.endsWith('SinChargeKeeper.pak'))){
    assert(drivers.some(n=>n.includes('/Game/Mods/InitCave.')),'Charge Keeper loaded',drivers);
 }
 // Loading the cave and recognising a moving charge are separate events.
 // Verify first visibility before issuing any weapon input.
 const visible=w=>call(w,'IsInViewport')&&call(w,'GetRenderOpacity')===1&&[0,3,4].includes(call(w,'GetVisibility'));
 const start=Date.now();
 const state=w=>[call(w,'IsInViewport'),call(w,'GetRenderOpacity'),call(w,'GetVisibility'),get(w,'Alpha')];
 log('initialCharge',{pulse:get(ctrl,'HasPulse'),left:state(left),right:state(right)});
 await until(()=>get(ctrl,'HasPulse')&&visible(left)&&visible(right),'visible before first draw',2200,40);
 assert(name(call(inv,'GetEquippedItem'))===name(call(inv,'GetItem',0)),'visible on starting primary',{delayMs:Date.now()-start,left:state(left),right:state(right)});
 for(const [i,slot] of [0,1,2,0].entries()){
    if(i)call(inv,'EquipCategory',slot);
    const values=[];
    for(let frame=0;frame<10;++frame){
       await wait(75);
       const a=get(left,'Alpha'), b=get(right,'Alpha');
       values.push(a);
       if(Math.abs(a-b)>.025)throw Error('Unmatched left and right charge '+a+' '+b);
       for(const widget of [left,right]){
          if(!visible(widget))throw Error('Wave hidden at slot '+slot+' sample '+frame+' '+JSON.stringify(state(widget)));
       }
    }
    const held=call(inv,'GetEquippedItem');
    assert(name(held)===name(call(inv,'GetItem',slot)),'active slot',name(held));
    const live=(FindAllOf('HUD_Crosshair_SinusoidalCharge_C')||[]).map(name).filter(n=>n?.includes('/Engine/Transient.')).sort();
    assert(live.length===2&&live.every((n,j)=>n===initial[j]),'same pair',live);
    assert(Math.max(...values)-Math.min(...values)>.015,'native charge',values);
    // Compare the same four-wave phase in every frame, including the first primary.
    await until(()=>get(left,'Alpha')<.85,'before peak',6500,60);
    await until(()=>get(left,'Alpha')>.94,'four waves',6800,30);
    log('peak',{i,slot,left:get(left,'Alpha'),right:get(right,'Alpha'),opacity:call(left,'GetRenderOpacity'),alignment:call(left,'GetAlignmentInViewport'),boundAt:get(ctrl,'LeftAlignment')});
    await windowEvent({op:'screen',name:'slot'+i});
 }
}
