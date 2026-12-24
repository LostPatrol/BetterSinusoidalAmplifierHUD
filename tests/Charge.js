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
 for(const [i,slot] of [0,1,2,0].entries()){
    if(i)call(inv,'EquipCategory',slot);
    await wait(550);
    const held=call(inv,'GetEquippedItem');
    assert(name(held)===name(call(inv,'GetItem',slot)),'active slot',name(held));
    const values=[];
    for(let frame=0;frame<5;++frame){
       await wait(280);
       const alpha=get(left,'Alpha');
       values.push(alpha);
       const expected=slot!==1?1:0;
       for(const widget of [left,right]){
          const opacity=call(widget,'GetRenderOpacity');
          if(opacity!==expected||Math.abs(get(widget,'Alpha')-alpha)>.01)throw Error('Incorrect pair '+i+' '+opacity);
       }
       if(frame===2)await windowEvent({op:'screen',name:'slot'+i});
    }
    assert(Math.max(...values)-Math.min(...values)>.015,'native charge',values);
 }
}
