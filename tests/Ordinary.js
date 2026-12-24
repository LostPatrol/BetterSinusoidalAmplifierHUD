// The isolated Driller profile starts without the overclock.
async function scenario(ctx){
 const inv=get(ctx.peer.pawn,'InventoryComponent');
 const gun=call(inv,'GetItem',1);
 const ctrl=actors('InitCave_C').find(x=>name(x.GetClass()).includes('SinusoidalAmplifierIndicator'));
 assert(name(gun)?.startsWith('WPN_MicrowaveGun_C')&&!name(get(gun,'ImpactParticleTerrain')).endsWith('_Sinusoidal'),'ordinary secondary',name(gun));
 for(const slot of [0,1,2,0]){
    call(inv,'EquipCategory',slot);
    await wait(850);
    assert(name(call(inv,'GetEquippedItem'))===name(call(inv,'GetItem',slot)),'equipped',slot);
    for(const side of ['LeftPulse','RightPulse']){
       const w=get(ctrl,side);
       assert(!get(ctrl,'HasPulse')&&!call(w,'GetRenderOpacity'),'no extra waves',side);
    }
 }
 await windowEvent({op:'screen',name:'ordinary'});
}
